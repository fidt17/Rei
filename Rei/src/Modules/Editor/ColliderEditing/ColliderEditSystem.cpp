#include "pch.h"
#include "ColliderEditSystem.h"

#include <algorithm>
#include <cmath>

#include "Common/Math/math.h"
#include "Modules/Editor/Actions/EditorActionStore.h"
#include "Modules/Editor/Actions/SphereColliderRadiusAction.h"
#include "Modules/Editor/TransformationControls/TransformationControl.h"
#include "glad/glad.h"
#include "Modules/Input/Input.h"
#include "rei_behaviours/physics/SphereCollider.h"
#include "rei_behaviours/render/camera/Camera.h"

namespace rei::editor
{
    ColliderEditSystem::ColliderEditSystem(const std::shared_ptr<ecs::World>& world, const std::shared_ptr<EditorActionStore>& actions)
        : System(world), _actions(actions), _controls(FILTER(TransformationControl))
    {
    }

    bool ColliderEditSystem::HasCollider(const ecs::Entity entity, const TransformationMode mode) const
    {
        if (IS_DEAD(entity)) return false;
        if (mode == EditCapsuleCollider) return HAS(entity, physics::CapsuleCollider);
        return mode == EditSphereCollider ? HAS(entity, physics::SphereCollider) : HAS(entity, physics::BoxCollider);
    }

    void ColliderEditSystem::OnUpdate()
    {
        const auto controlEntity = _controls->First();
        if (IS_DEAD(controlEntity) || !IsColliderEditMode(GET(controlEntity, TransformationControl).Mode))
        {
            CancelDrag();
            _target = ecs::NULL_ENTITY;
            return;
        }

        auto& control = GET(controlEntity, TransformationControl);
        const auto selected = control.PrimaryTargetEntity;
        if (control.TargetEntities.size() != 1 || !HasCollider(selected, control.Mode) ||
            (_target != ecs::NULL_ENTITY && _target != selected))
        {
            CancelDrag();
            _target = ecs::NULL_ENTITY;
            control.Mode = Movement;
            return;
        }
        if (_mode != control.Mode) CancelDrag();
        _mode = control.Mode;
        _target = selected;

        const auto camera = render::Camera::GetMainCamera();
        if (camera.IsNull())
        {
            CancelDrag();
            return;
        }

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

            UpdateDrag(camera.Get().GetScreenPointToRay(x, y));
            if (released) CommitDrag();
        }

        UpdateHandles(camera.Get(), x, y);
    }

    ColliderEditSystem::Bounds ColliderEditSystem::ReadBounds() const
    {
        if (_mode == EditSphereCollider) return GET(_target, physics::SphereCollider).GetRadius();
        if (_mode == EditCapsuleCollider)
        {
            const auto& capsule = GET(_target, physics::CapsuleCollider);
            return CapsuleColliderBoundsAction::Bounds{capsule.GetRadius(), capsule.GetHeight()};
        }
        const auto& box = GET(_target, physics::BoxCollider);
        return BoxColliderChangeAction::Bounds{box.GetCenter(), box.GetSize()};
    }

    void ColliderEditSystem::CancelDrag()
    {
        if (!_drag) return;
        if (HasCollider(_target, _mode))
        {
            if (_mode == EditCapsuleCollider)
            {
                auto& capsule = GET(_target, physics::CapsuleCollider);
                const auto& before = std::get<CapsuleColliderBoundsAction::Bounds>(_drag->Before);
                capsule.SetBounds(capsule.GetCenter(), before.Radius, before.Height);
            }
            else if (_mode == EditSphereCollider)
            {
                auto& sphere = GET(_target, physics::SphereCollider);
                sphere.SetBounds(sphere.GetCenter(), std::get<f32>(_drag->Before));
            }
            else
            {
                const auto& before = std::get<BoxColliderChangeAction::Bounds>(_drag->Before);
                GET(_target, physics::BoxCollider).SetBounds(before.Center, before.Size);
            }
        }
        _drag.reset();
    }

    void ColliderEditSystem::CommitDrag()
    {
        if (_mode == EditCapsuleCollider)
        {
            const auto before = std::get<CapsuleColliderBoundsAction::Bounds>(_drag->Before);
            const auto after = std::get<CapsuleColliderBoundsAction::Bounds>(ReadBounds());
            if (before != after)
                _actions->RecordApplied(std::make_unique<CapsuleColliderBoundsAction>(GET_REF(_target, physics::CapsuleCollider), before, after));
        }
        else if (_mode == EditSphereCollider)
        {
            const auto before = std::get<f32>(_drag->Before);
            const auto after = GET(_target, physics::SphereCollider).GetRadius();
            if (before != after)
                _actions->RecordApplied(std::make_unique<SphereColliderRadiusAction>(GET_REF(_target, physics::SphereCollider), before, after));
        }
        else
        {
            const auto& before = std::get<BoxColliderChangeAction::Bounds>(_drag->Before);
            const auto after = std::get<BoxColliderChangeAction::Bounds>(ReadBounds());
            if (glm::vec3(before.Center) != glm::vec3(after.Center) || glm::vec3(before.Size) != glm::vec3(after.Size))
                _actions->RecordApplied(std::make_unique<BoxColliderChangeAction>(GET_REF(_target, physics::BoxCollider), before, after));
        }
        _drag.reset();
    }

    void ColliderEditSystem::UpdateDrag(const math::Ray& ray)
    {
        const auto& drag = *_drag;
        math::Vector3 point;
        if (std::abs(math::Vector3::Dot(drag.Plane.Normal, ray.Direction)) < 0.05f ||
            !math::PlaneRayIntersection(drag.Plane, ray, point)) return;

        const auto delta = math::Vector3::Dot(point - drag.StartPoint, drag.Direction) / drag.WorldScale;
        if (!std::isfinite(delta)) return;
        if (_mode == EditCapsuleCollider)
        {
            constexpr f32 MIN_RADIUS = 0.005f;
            auto& capsule = GET(_target, physics::CapsuleCollider);
            auto bounds = std::get<CapsuleColliderBoundsAction::Bounds>(drag.Before);
            if (drag.Face / 2 == 1) bounds.Height = (std::max)(bounds.Radius * 2, bounds.Height + delta * 2);
            else bounds.Radius = std::clamp(bounds.Radius + delta, (std::min)(MIN_RADIUS, bounds.Radius), bounds.Height * 0.5f);

            capsule.SetBounds(capsule.GetCenter(), bounds.Radius, bounds.Height);
            return;
        }
        if (_mode == EditSphereCollider)
        {
            constexpr f32 MIN_RADIUS = 0.005f;
            auto& sphere = GET(_target, physics::SphereCollider);
            const auto radius = std::get<f32>(drag.Before);
            sphere.SetBounds(sphere.GetCenter(), std::max(std::min(MIN_RADIUS, radius), radius + delta));
            return;
        }

        constexpr f32 MIN_SIZE = 0.01f;
        const auto axis = drag.Face / 2;
        const auto sign = drag.Face % 2 == 0 ? 1.0f : -1.0f;
        const auto& before = std::get<BoxColliderChangeAction::Bounds>(drag.Before);
        auto size = glm::vec3(before.Size);
        auto center = glm::vec3(before.Center);
        const auto newSize = std::max(std::min(MIN_SIZE, size[axis]), size[axis] + delta);
        center[axis] += sign * (newSize - size[axis]) * 0.5f;
        size[axis] = newSize;
        GET(_target, physics::BoxCollider).SetBounds(center, size);
    }
}
