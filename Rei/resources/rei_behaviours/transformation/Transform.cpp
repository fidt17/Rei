#include "pch.h"

#include <atomic>
#include <cmath>

#include "Transform.h"
#include "Common/Profiling/ProfileMarkers.h"
#include "Common/Transform/TransformChangedTag.h"
#include "Common/Transform/TransformHierarchyUtility.h"

#include "glm/gtc/quaternion.hpp"
#include "glm/ext/quaternion_trigonometric.hpp"
#include "Modules/Components/EntityInfo.h"
#include "Modules/EntityManagement/EntityManager.h"

namespace rei
{
    namespace
    {
        math::Vector3 ExtractScale(const glm::mat4& matrix)
        {
            return {glm::length(glm::vec3(matrix[0])), glm::length(glm::vec3(matrix[1])), glm::length(glm::vec3(matrix[2]))};
        }

        glm::quat ExtractRotation(const glm::mat4& matrix)
        {
            const auto scale = ExtractScale(matrix);
            glm::mat3 rotation;
            rotation[0] = scale.x == 0 ? glm::vec3(1, 0, 0) : glm::vec3(matrix[0]) / scale.x;
            rotation[1] = scale.y == 0 ? glm::vec3(0, 1, 0) : glm::vec3(matrix[1]) / scale.y;
            rotation[2] = scale.z == 0 ? glm::vec3(0, 0, 1) : glm::vec3(matrix[2]) / scale.z;
            return glm::normalize(glm::quat_cast(rotation));
        }

        math::Vector3 ToLocalPosition(const glm::mat4& parentMatrix, const math::Vector3& worldPosition)
        {
            return math::Vector3(glm::inverse(parentMatrix) * glm::vec4(glm::vec3(worldPosition), 1.0f));
        }
    }

    void Transform::Reset()
    {
        _position = math::Vector3(0, 0, 0);
        _rotation = math::Vector3(0, 0, 0);
        _scale = math::Vector3(1, 1, 1);
        _parent = 0;
        _order = 0;
        _quaternion = glm::quat(1, 0, 0, 0);
        _parentEntity = ecs::NULL_ENTITY;
        MarkChanged();
    }

    void Transform::AfterREI_SET()
    {
        _quaternion = GetQuaternion(_rotation);

        ECS_WORLD(GetInternalWorld())
        if (_parent == 0)
        {
            _parentEntity = ecs::NULL_ENTITY;
        }
        else
        {
            _parentEntity = GetEntityManager().GetBySceneId(_parent);
            if (_parentEntity == GetEntity())
            {
                _parentEntity = ecs::NULL_ENTITY;
                _parent = 0;
            }
            else if (IS_DEAD(_parentEntity) || !HAS(_parentEntity, EntityInfo))
            {
                _parentEntity = ecs::NULL_ENTITY;
            }
        }
        MarkChanged();
    }

    void Transform::BeforeREI_GET()
    {
        _rotation = math::GetEulerAngles(_quaternion, _rotation);

        ECS_WORLD(GetInternalWorld())
        if (IS_DEAD(_parentEntity) || !HAS(_parentEntity, EntityInfo))
        {
            _parent = 0;
        }
        else
        {
            _parent = GET(_parentEntity, EntityInfo).Id;
        }
    }

    const math::Vector3& Transform::GetLocalPosition() const
    {
        return _position;
    }

    const math::Vector3& Transform::GetLocalScale() const
    {
        return _scale;
    }

    const glm::quat& Transform::GetLocalRotation() const
    {
        return _quaternion;
    }

    void Transform::SetLocalPosition(const math::Vector3& position)
    {
        if (glm::vec3(_position) == glm::vec3(position)) return;
        _position = position;
        MarkChanged();
    }

    void Transform::SetLocalScale(const math::Vector3& scale)
    {
        if (glm::vec3(_scale) == glm::vec3(scale)) return;
        _scale = scale;
        MarkChanged();
    }

    void Transform::MarkChanged() const
    {
        _worldMatrixVersion = 0;
        const auto entity = GetEntity();
        if (entity == ecs::NULL_ENTITY) return;
        const auto world = GetInternalWorld();
        if (!world) return;
        const auto registry = world->GetRegistry();
        if (registry->IsAlive(entity)) registry->Get<TransformChangedTag>(entity).FromPhysics = false;
    }

    void Transform::SetWorldPosition(const math::Vector3& worldPosition)
    {
        ECS_WORLD(GetInternalWorld())

        if (IS_DEAD(_parentEntity))
        {
            SetLocalPosition(worldPosition);
            return;
        }

        if (!HAS(_parentEntity, Transform))
        {
            REI_THROW("Parent entity is missing Transform")
        }

        const auto& parentTransform = GET(_parentEntity, Transform);
        SetLocalPosition(ToLocalPosition(parentTransform.GetWorldModelMatrix(), worldPosition));
    }

    void Transform::SetWorldRotation(const glm::quat& worldRotation)
    {
        ECS_WORLD(GetInternalWorld())

        if (IS_DEAD(_parentEntity))
        {
            SetRotation(worldRotation);
            return;
        }

        if (!HAS(_parentEntity, Transform))
        {
            REI_THROW("Parent entity is missing Transform")
        }

        const auto& parentTransform = GET(_parentEntity, Transform);
        const auto parentRotation = parentTransform.GetWorldRotation();
        SetRotation(glm::normalize(glm::inverse(parentRotation) * worldRotation));
    }

    bool Transform::SetWorldPositionAndRotation(const math::Vector3& worldPosition, const glm::quat& worldRotation)
    {
        ECS_WORLD(GetInternalWorld())

        auto localPosition = worldPosition;
        auto localRotation = worldRotation;
        if (IS_ALIVE(_parentEntity))
        {
            if (!HAS(_parentEntity, Transform))
            {
                REI_THROW("Parent entity is missing Transform")
            }

            const auto& parentMatrix = GET(_parentEntity, Transform).GetWorldModelMatrix();
            const auto determinant = glm::determinant(parentMatrix);
            if (!std::isfinite(determinant) || determinant == 0.0f) return false;

            localPosition = ToLocalPosition(parentMatrix, worldPosition);
            localRotation = glm::normalize(glm::inverse(ExtractRotation(parentMatrix)) * worldRotation);
        }

        const bool positionChanged = glm::vec3(_position) != glm::vec3(localPosition);
        const bool rotationChanged = UpdateLocalRotation(localRotation);
        if (positionChanged) _position = localPosition;
        if (positionChanged || rotationChanged) MarkChanged();
        return true;
    }

    void Transform::SetWorldScale(const math::Vector3& worldScale)
    {
        ECS_WORLD(GetInternalWorld())

        if (IS_DEAD(_parentEntity))
        {
            SetLocalScale(worldScale);
            return;
        }

        if (!HAS(_parentEntity, Transform))
        {
            REI_THROW("Parent entity is missing Transform")
        }

        const auto parentScale = GET(_parentEntity, Transform).GetWorldScale();
        SetLocalScale({
            parentScale.x == 0 ? worldScale.x : worldScale.x / parentScale.x,
            parentScale.y == 0 ? worldScale.y : worldScale.y / parentScale.y,
            parentScale.z == 0 ? worldScale.z : worldScale.z / parentScale.z
        });
    }

    math::Vector3 Transform::GetWorldPosition() const
    {
        return math::Vector3(GetWorldModelMatrix()[3]);
    }

    math::Vector3 Transform::GetWorldScale() const
    {
        return ExtractScale(GetWorldModelMatrix());
    }

    glm::quat Transform::GetWorldRotation() const
    {
        return ExtractRotation(GetWorldModelMatrix());
    }

    ecs::Entity Transform::GetParent() const
    {
        return _parentEntity;
    }

    i32 Transform::GetChildOrder() const
    {
        return _order;
    }

    std::vector<ecs::Entity> Transform::GetChildren() const
    {
        ECS_WORLD(GetInternalWorld())

        const auto& entityInfoFilter = FILTER(EntityInfo);
        std::vector<ecs::Entity> children;

        FOR(child, entityInfoFilter)
        {
            if (IS_DEAD(child) || !HAS(child, Transform)) continue;

            const auto& childTransform = GET(child, Transform);

            if (childTransform.GetParent() != GetEntity()) continue;

            children.push_back(child);
        }

        std::ranges::sort(children, [&](const ecs::Entity& a, const ecs::Entity& b)
        {
            const auto& aTransform = GET(a, Transform);
            const auto& bTransform = GET(b, Transform);
            return aTransform.GetChildOrder() < bTransform.GetChildOrder();
        });

        return children;
    }

    void Transform::Translate(const math::Vector3& translation)
    {
        SetLocalPosition(_position + translation);
    }

    void Transform::SetRotation(const math::Vector3& eulerAngles)
    {
        SetRotation(GetQuaternion(eulerAngles));
    }

    void Transform::SetRotation(const glm::quat& quaternion)
    {
        if (UpdateLocalRotation(quaternion)) MarkChanged();
    }

    bool Transform::UpdateLocalRotation(const glm::quat& rotation)
    {
        if (_quaternion == rotation) return false;
        _quaternion = rotation;
        _rotation = math::GetEulerAngles(_quaternion, _rotation);
        return true;
    }

    void Transform::SetParent(const ecs::Entity parent)
    {
        if (parent == GetEntity()) return;

        ECS_WORLD(GetInternalWorld())

        const bool changed = _parentEntity != parent;
        _parentEntity = parent;

        if (IS_DEAD(parent) || !HAS(parent, EntityInfo))
        {
            _parent = 0;
        }
        else
        {
            _parent = GET(parent, EntityInfo).Id;
        }
        if (changed) MarkChanged();
    }

    void Transform::SetParent(const ecs::Entity parent, const i32 order)
    {
        transform_utility::MoveWithOrder(*this, parent, order);
    }

    void Transform::SetChildOrder(const i32 order)
    {
        _order = order;
    }

    i32 Transform::GetMaxChildOrder() const
    {
        ECS_WORLD(GetInternalWorld())

        i32 maxOrder = -1;
        const auto& entityInfoFilter = FILTER(EntityInfo);
        FOR(e, entityInfoFilter)
        {
            if (IS_DEAD(e) || !HAS(e, Transform) || !HAS(e, EntityInfo)) continue;

            const auto& transform = GET(e, Transform);
            if (transform.GetParent() != GetEntity()) continue;

            maxOrder = std::max(maxOrder, transform.GetChildOrder());
        }

        return maxOrder;
    }

    void Transform::RotateWorld(f32 angle, const math::Vector3& axis)
    {
        const f32 angleRad = glm::radians(angle);

        const glm::quat delta = angleAxis(angleRad, glm::vec3(math::Vector3::Normalize(axis)));

        SetRotation(normalize(delta * _quaternion));
    }

    void Transform::RotateLocal(const f32 angle, const math::Vector3& axis)
    {
        const f32 angleRad = glm::radians(angle);

        const glm::quat delta = angleAxis(angleRad, glm::vec3(math::Vector3::Normalize(axis)));

        SetRotation(normalize(_quaternion * delta));
    }

    glm::mat4 Transform::CalculateModelMatrix() const
    {
        return GetTransformationMatrix(_position, _quaternion, _scale);
    }

    glm::mat4 Transform::CalculateWorldModelMatrix() const
    {
        return GetWorldModelMatrix();
    }

    const glm::mat4& Transform::GetWorldModelMatrix() const
    {
        if (_parentEntity != ecs::NULL_ENTITY)
        {
            ECS_WORLD(GetInternalWorld())
            if (IS_ALIVE(_parentEntity))
            {
                if (!HAS(_parentEntity, Transform))
                {
                    REI_THROW("Parent entity is missing Transform")
                }

                const auto& parent = GET(_parentEntity, Transform);
                const auto& parentMatrix = parent.GetWorldModelMatrix();
                const auto parentVersion = parent._worldMatrixVersion;
                if (_worldMatrixVersion == 0 || _parentWorldMatrixVersion != parentVersion)
                    CacheWorldModelMatrix(parentMatrix * CalculateModelMatrix(), parentVersion);
                return _worldModelMatrix;
            }
        }

        if (_worldMatrixVersion == 0 || _parentWorldMatrixVersion != 0)
            CacheWorldModelMatrix(CalculateModelMatrix(), 0);
        return _worldModelMatrix;
    }

    void Transform::CacheWorldModelMatrix(const glm::mat4& matrix, const u64 parentVersion) const
    {
        // Versions also distinguish replacement Transform components on the same entity.
        static std::atomic<u64> nextVersion{1};
        _worldModelMatrix = matrix;
        _parentWorldMatrixVersion = parentVersion;
        _worldMatrixVersion = nextVersion.fetch_add(1, std::memory_order_relaxed);
        profiling::Count(profiling::markers::WORLD_MATRIX_BUILDS.Id);
    }

    math::Vector3 Transform::GetForward() const
    {
        return _quaternion * glm::vec3(0, 0, 1);
    }

    math::Vector3 Transform::GetRight() const
    {
        return _quaternion * glm::vec3(1, 0, 0);
    }

    math::Vector3 Transform::GetUp() const
    {
        return _quaternion * glm::vec3(0, 1, 0);
    }

    Transform::operator std::string() const
    {
        auto f = std::format("P: {}\nR: {}\nS: {}", std::string(_position), std::string(_rotation), std::string(_scale));
        return std::string(f);
    }
}
