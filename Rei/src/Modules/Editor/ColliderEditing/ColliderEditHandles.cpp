#include "pch.h"
#include "ColliderEditSystem.h"

#include <algorithm>
#include <array>
#include <cmath>

#include "Common/Math/math.h"
#include "Modules/Editor/EditorPointerInteractionState.h"
#include "Modules/Render/Modules/Overlay/Gizmos.h"
#include "Modules/Input/Input.h"
#include "rei_behaviours/physics/SphereCollider.h"
#include "rei_behaviours/render/camera/Camera.h"
#include "rei_behaviours/transformation/Transform.h"

namespace rei::editor
{
    namespace
    {
        constexpr f32 HANDLE_SIZE_PX = 9.0f;
        constexpr f32 HANDLE_PICK_RADIUS_PX = 7.0f;

        f32 FaceSign(const i32 face) { return face % 2 == 0 ? 1.0f : -1.0f; }
    }

    ColliderEditSystem::Geometry ColliderEditSystem::ReadGeometry() const
    {
        if (_mode == EditCapsuleCollider)
        {
            const auto& capsule = GET(_target, physics::CapsuleCollider);
            const auto& transform = capsule.GetTransform();
            const auto rotation = transform.GetWorldRotation();
            const auto scale = transform.GetWorldScale();
            const auto shape = std::get<physics::CapsuleShape>(capsule.GetBodyShape(scale));
            const auto radialScale = shape.Radius / capsule.GetRadius();
            return {transform.GetWorldPosition() + shape.Center.Rotate(rotation),
                glm::vec3(shape.Radius, shape.CylinderHalfHeight + shape.Radius, shape.Radius),
                glm::vec3(radialScale, std::abs(scale.y), radialScale), rotation};
        }

        if (_mode == EditSphereCollider)
        {
            const auto& sphere = GET(_target, physics::SphereCollider);
            const auto& transform = sphere.GetTransform();
            const auto rotation = transform.GetWorldRotation();
            const auto localScale = transform.GetWorldScale();
            const auto worldScale = (std::max)({std::abs(localScale.x), std::abs(localScale.y), std::abs(localScale.z)});
            const auto shape = std::get<physics::SphereShape>(sphere.GetBodyShape(localScale));
            return {transform.GetWorldPosition() + shape.Center.Rotate(rotation), glm::vec3(shape.Radius),
                glm::vec3(worldScale), rotation};
        }

        const auto& box = GET(_target, physics::BoxCollider);
        const auto& transform = box.GetTransform();
        const auto scale = glm::vec3(transform.GetWorldScale());
        const auto rotation = transform.GetWorldRotation();
        const auto shape = std::get<physics::BoxShape>(box.GetBodyShape(transform.GetWorldScale()));
        return {transform.GetWorldPosition() + shape.Center.Rotate(rotation), glm::vec3(box.GetSize()) * scale * 0.5f,
            scale, rotation};
    }

    void ColliderEditSystem::UpdateHandles(const render::Camera& camera, const f32 x, const f32 y)
    {
        const auto geometry = ReadGeometry();
        if (!glm::all(glm::greaterThan(geometry.HalfExtents, glm::vec3(0)))) return;

        i32 width = 0, height = 0;
        camera.GetOutputSize(width, height);
        if (width <= 0 || height <= 0) return;
        const auto view = camera.GetViewMatrix();
        const auto projection = camera.GetProjectionMatrix();
        const bool hideCenteredHandles = _mode != EditBoxCollider;
        const auto screenCenter = hideCenteredHandles ? camera.WorldToScreenPosition(geometry.Center) : math::Vector3{};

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
            if (geometry.Scale[axis] <= 0) continue;
            glm::vec3 localDirection(0);
            localDirection[axis] = FaceSign(face);
            const auto direction = geometry.Rotation * localDirection;
            const auto position = glm::vec3(geometry.Center) + direction * geometry.HalfExtents[axis];
            const auto viewPosition = view * glm::vec4(position, 1);
            const auto clip = projection * viewPosition;
            if (!(clip.w > 0 && std::abs(clip.z) <= clip.w)) continue;

            const auto screen = camera.WorldToScreenPosition(position);
            if (hideCenteredHandles && std::hypot(screen.x - screenCenter.x, screen.y - screenCenter.y) < HANDLE_SIZE_PX) continue;

            handles[face] = {position, direction, camera.CalculateConstantScale(position, 10.0f * HANDLE_SIZE_PX / static_cast<f32>(height))};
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
                    _drag = Drag{ReadBounds(), plane, point, handle.Direction,
                        camera.GetEntity(), Input::GetSourceRevision(), hovered, geometry.Scale[hovered / 2]};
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
