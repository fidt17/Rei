#include "pch.h"
#include "BoxColliderEditSystem.h"

#include <algorithm>
#include <array>
#include <cmath>

#include "Common/Math/math.h"
#include "Modules/Editor/Actions/EditorActionStore.h"
#include "Modules/Editor/EditorPointerInteractionState.h"
#include "Modules/Editor/TransformationControls/TransformationControl.h"
#include "Modules/Render/Modules/Gizmos.h"
#include "Modules/Input/Input.h"
#include "rei_behaviours/render/camera/Camera.h"
#include "rei_behaviours/transformation/Transform.h"

namespace rei::editor
{
    namespace
    {
        constexpr f32 HANDLE_SIZE_PX = 9.0f;
        constexpr f32 HANDLE_PICK_RADIUS_PX = 7.0f;
        constexpr f32 MIN_SIZE = 0.01f;

        f32 FaceSign(const i32 face) { return face % 2 == 0 ? 1.0f : -1.0f; }
    }

    BoxColliderEditSystem::BoxColliderEditSystem(const std::shared_ptr<ecs::World>& world,
        const std::shared_ptr<EditorActionStore>& actions) : System(world), _actions(actions), _controls(FILTER(TransformationControl))
    {
    }

    void BoxColliderEditSystem::OnUpdate()
    {
        const auto controlEntity = _controls->First();
        if (IS_DEAD(controlEntity) || GET(controlEntity, TransformationControl).Mode != EditBoxCollider)
        {
            CancelDrag();
            _target = ecs::NULL_ENTITY;
            return;
        }

        auto& control = GET(controlEntity, TransformationControl);
        const auto selected = control.PrimaryTargetEntity;
        if (control.TargetEntities.size() != 1 || IS_DEAD(selected) || !HAS(selected, physics::BoxCollider) ||
            (_target != ecs::NULL_ENTITY && _target != selected))
        {
            CancelDrag();
            _target = ecs::NULL_ENTITY;
            control.Mode = Movement;
            return;
        }
        _target = selected;

        const auto camera = render::Camera::GetMainCamera();
        if (camera.IsNull())
        {
            CancelDrag();
            return;
        }

        auto& box = GET(_target, physics::BoxCollider);
        f32 x = 0, y = 0;
        Input::GetMousePosition(x, y);
        if (Input::IsKeyPressed(GLFW_KEY_ESCAPE))
        {
            if (_drag) CancelDrag();
            else control.Mode = Movement;
            return;
        }

        if (_drag)
        {
            const bool released = Input::IsMouseButtonReleased(GLFW_MOUSE_BUTTON_LEFT);
            if (_drag->InputSource != Input::GetSourceRevision() || _drag->Camera != camera.Get().GetEntity() ||
                (!Input::IsMouseButtonDown(GLFW_MOUSE_BUTTON_LEFT) && !released))
            {
                CancelDrag();
                return;
            }

            UpdateDrag(box, camera.Get().GetScreenPointToRay(x, y));
            if (released)
            {
                const auto& before = _drag->Before;
                const BoxColliderChangeAction::Bounds after{box.GetCenter(), box.GetSize()};
                if (glm::vec3(before.Center) != glm::vec3(after.Center) || glm::vec3(before.Size) != glm::vec3(after.Size))
                    _actions->RecordApplied(std::make_unique<BoxColliderChangeAction>(GET_REF(_target, physics::BoxCollider), before, after));
                _drag.reset();
            }
        }

        UpdateHandles(box, camera.Get(), x, y);
    }

    void BoxColliderEditSystem::CancelDrag()
    {
        if (!_drag) return;
        if (!IS_DEAD(_target) && HAS(_target, physics::BoxCollider))
            GET(_target, physics::BoxCollider).SetBounds(_drag->Before.Center, _drag->Before.Size);
        _drag.reset();
    }

    void BoxColliderEditSystem::UpdateDrag(physics::BoxCollider& box, const math::Ray& ray)
    {
        const auto& drag = *_drag;
        math::Vector3 point;
        if (std::abs(math::Vector3::Dot(drag.Plane.Normal, ray.Direction)) < 0.05f ||
            !math::PlaneRayIntersection(drag.Plane, ray, point)) return;

        const auto axis = drag.Face / 2;
        auto size = glm::vec3(drag.Before.Size);
        auto center = glm::vec3(drag.Before.Center);
        const auto delta = math::Vector3::Dot(point - drag.StartPoint, drag.Direction) / drag.WorldScale;
        if (!std::isfinite(delta)) return;
        const auto minimum = std::min(MIN_SIZE, size[axis]);
        const auto newSize = std::max(minimum, size[axis] + delta);
        center[axis] += FaceSign(drag.Face) * (newSize - size[axis]) * 0.5f;
        size[axis] = newSize;
        box.SetBounds(center, size);
    }

    void BoxColliderEditSystem::UpdateHandles(const physics::BoxCollider& box, const render::Camera& camera, const f32 x, const f32 y)
    {
        const auto& transform = box.GetTransform();
        const auto scale = glm::vec3(transform.GetWorldScale());
        const auto rotation = transform.GetWorldRotation();
        const auto worldSize = glm::vec3(box.GetSize()) * scale;
        if (glm::any(glm::lessThanEqual(worldSize, glm::vec3(0)))) return;
        const auto worldCenter = glm::vec3(transform.GetWorldPosition()) + rotation * (glm::vec3(box.GetCenter()) * scale);

        i32 width = 0, height = 0;
        camera.GetOutputSize(width, height);
        if (width <= 0 || height <= 0) return;
        const auto view = camera.GetViewMatrix();
        const auto projection = camera.GetProjectionMatrix();

        struct Handle
        {
            math::Vector3 Position;
            math::Vector3 Direction;
            f32 Size = 0;
        };
        std::array<Handle, 6> handles{};
        i32 hovered = -1;
        f32 bestDistance = 0, bestDepth = 0;
        for (i32 face = 0; face < static_cast<i32>(handles.size()); ++face)
        {
            const auto axis = face / 2;
            glm::vec3 localDirection(0);
            localDirection[axis] = FaceSign(face);
            const auto direction = rotation * localDirection;
            const auto position = worldCenter + direction * (worldSize[axis] * 0.5f);
            const auto viewPosition = view * glm::vec4(position, 1);
            const auto clip = projection * viewPosition;
            if (!(clip.w > 0 && std::abs(clip.z) <= clip.w)) continue;

            handles[face] = {position, direction, camera.CalculateConstantScale(position, 10.0f * HANDLE_SIZE_PX / static_cast<f32>(height))};
            const auto screen = camera.WorldToScreenPosition(position);
            const auto dx = std::abs(x - screen.x);
            const auto dy = std::abs(y - screen.y);
            if (dx > HANDLE_PICK_RADIUS_PX || dy > HANDLE_PICK_RADIUS_PX) continue;
            const auto distance = dx * dx + dy * dy;
            const auto depth = -viewPosition.z;
            if (hovered >= 0 && (distance > bestDistance || (distance == bestDistance && depth >= bestDepth))) continue;
            hovered = face;
            bestDistance = distance;
            bestDepth = depth;
        }

        if (!_drag && hovered >= 0 && Input::IsMouseButtonPressed(GLFW_MOUSE_BUTTON_LEFT) && !Input::IsMouseButtonDown(GLFW_MOUSE_BUTTON_RIGHT))
        {
            EditorPointerInteractionState::Consume();
            const auto ray = camera.GetScreenPointToRay(x, y);
            const auto& handle = handles[hovered];
            const auto direction = glm::vec3(handle.Direction);
            const auto rayDirection = glm::vec3(ray.Direction);
            const auto normal = rayDirection - direction * glm::dot(rayDirection, direction);
            if (glm::dot(normal, normal) >= 0.04f)
            {
                const math::Plane plane(glm::normalize(normal), handle.Position);
                math::Vector3 point;
                if (math::PlaneRayIntersection(plane, ray, point))
                    _drag = Drag{{box.GetCenter(), box.GetSize()}, plane, point, handle.Direction,
                        camera.GetEntity(), Input::GetSourceRevision(), hovered, scale[hovered / 2]};
            }
        }

        const auto highlighted = _drag ? _drag->Face : hovered;
        const auto cameraRotation = camera.GetTransform().GetWorldRotation();
        GetGizmos().EnqueueDrawCommand([handles, highlighted, cameraRotation](render::Gizmos& gizmos)
        {
            for (i32 face = 0; face < static_cast<i32>(handles.size()); ++face)
            {
                const auto& handle = handles[face];
                if (handle.Size <= 0) continue;
                const auto color = face == highlighted ? render::Color(1.0f, 0.88f, 0.32f, 1.0f) : render::Color(0.4f, 1.0f, 0.55f, 1.0f);
                const auto size = handle.Size;
                gizmos.DrawBox(handle.Position, {size, size, size}, cameraRotation, color, false);
            }
        });
    }
}
