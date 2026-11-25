#pragma once

#include <optional>

#include "Common/Math/Plane.h"
#include "Common/Math/Ray.h"
#include "Ecs/System.h"
#include "Modules/Editor/Actions/BoxColliderChangeAction.h"

namespace rei::render { class Camera; }

namespace rei::editor
{
    class EditorActionStore;

    class BoxColliderEditSystem final : public ecs::System
    {
        struct Drag
        {
            BoxColliderChangeAction::Bounds Before;
            math::Plane Plane;
            math::Vector3 StartPoint;
            math::Vector3 Direction;
            ecs::Entity Camera;
            u64 InputSource;
            i32 Face;
            f32 WorldScale;
        };

    public:
        BoxColliderEditSystem(const std::shared_ptr<ecs::World>& world, const std::shared_ptr<EditorActionStore>& actions);
        void OnUpdate() override;

    private:
        void CancelDrag();
        void UpdateDrag(physics::BoxCollider& box, const math::Ray& ray);
        void UpdateHandles(const physics::BoxCollider& box, const render::Camera& camera, f32 x, f32 y);

        std::shared_ptr<EditorActionStore> _actions;
        std::shared_ptr<ecs::Filter> _controls;
        ecs::Entity _target = ecs::NULL_ENTITY;
        std::optional<Drag> _drag;
    };
}
