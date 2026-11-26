#include "pch.h"
#include "BoxCollider.h"

#include <cmath>

#include "Modules/Components/ActiveTag.h"
#include "Modules/Editor/TransformationControls/TransformationControl.h"
#include "Modules/EntityManagement/EntityManager.h"
#include "Modules/Physics/Components/ColliderChangedTag.h"
#include "Modules/Render/Modules/Gizmos.h"
#include "rei_behaviours/transformation/Transform.h"

namespace rei::physics
{
    const math::Vector3& BoxCollider::GetSize() const
    {
        return _size;
    }

    const math::Vector3& BoxCollider::GetCenter() const
    {
        return _center;
    }

    const assets::AssetRef<PhysicsMaterial>& BoxCollider::GetMaterial() const
    {
        return _material;
    }

    bool BoxCollider::SetBounds(const math::Vector3& center, const math::Vector3& size)
    {
        if (!std::isfinite(center.x) || !std::isfinite(center.y) || !std::isfinite(center.z)) return false;
        if (!std::isfinite(size.x) || !std::isfinite(size.y) || !std::isfinite(size.z) ||
            size.x <= 0.0f || size.y <= 0.0f || size.z <= 0.0f) return false;
        if (glm::vec3(_center) == glm::vec3(center) && glm::vec3(_size) == glm::vec3(size)) return false;
        _center = center;
        _size = size;
        MarkChanged();
        return true;
    }

    void BoxCollider::Init()
    {
        MarkChanged();
    }

    void BoxCollider::OnGizmosSelected()
    {
        ECS_WORLD(GetInternalWorld());
        const auto active = HAS(GetEntity(), ActiveTag) && IsEnabled();
        const auto& transform = GetTransform();
        const auto scale = transform.GetWorldScale();
        const auto rotation = transform.GetWorldRotation();
        const auto center = transform.GetWorldPosition() + (GetCenter() * scale).Rotate(rotation);
        const auto size = GetSize() * scale;
        const auto controls = FILTER(editor::TransformationControl)->First();
        if (!IS_DEAD(controls))
        {
            const auto& tool = GET(controls, editor::TransformationControl);
            if (tool.Mode == editor::EditBoxCollider && tool.PrimaryTargetEntity == GetEntity() && tool.TargetEntities.size() == 1)
            {
                GetGizmos().DrawSelectionBox(center, size, rotation, render::Color(0.56f, 1.0f, 0.29f, 1.0f), 0.55f);
                return;
            }
        }
        GetGizmos().DrawSelectionBox(center, size, rotation, render::Color(0.32f, 0.94f, 0.46f, active ? 0.9f : 0.4f));
    }

    void BoxCollider::AfterREI_SET()
    {
        if (_material.Id.empty())
        {
            _material.Id = REI_DEFAULT_PHYSICS_MATERIAL_ID;
            GetEntityManager().GetBehaviourRegistry().ResolveBehaviourDependencies(GetEntity(), GetBehaviourId());
        }
        MarkChanged();
    }

    void BoxCollider::Enable()
    {
        if (IsEnabled()) return;
        Behaviour::Enable();
        MarkChanged();
    }

    void BoxCollider::Disable()
    {
        if (!IsEnabled()) return;
        Behaviour::Disable();
        MarkChanged();
    }

    void BoxCollider::MarkChanged() const
    {
        const auto entity = GetEntity();
        if (entity == ecs::NULL_ENTITY) return;
        const auto world = GetInternalWorld();
        if (!world) return;
        const auto registry = world->GetRegistry();
        if (registry->IsAlive(entity)) registry->Get<ColliderChangedTag>(entity);
    }
}
