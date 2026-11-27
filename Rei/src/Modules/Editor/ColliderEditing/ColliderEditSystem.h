#pragma once

#include <optional>
#include <variant>

#include "Common/Math/Plane.h"
#include "Common/Math/Ray.h"
#include "Ecs/System.h"
#include "glm/gtc/quaternion.hpp"
#include "Modules/Editor/Actions/BoxColliderChangeAction.h"
#include "Modules/Editor/Actions/CapsuleColliderBoundsAction.h"
#include "Modules/Editor/TransformationControls/TransformationMode.h"

namespace rei::render { class Camera; }

namespace rei::editor
{
    class EditorActionStore;

    class ColliderEditSystem final : public ecs::System
    {
        using Bounds = std::variant<BoxColliderChangeAction::Bounds, f32, CapsuleColliderBoundsAction::Bounds>;

        struct Drag
        {
            Bounds Before;
            math::Plane Plane;
            math::Vector3 StartPoint;
            math::Vector3 Direction;
            ecs::Entity Camera;
            u64 InputSource;
            i32 Face;
            f32 WorldScale;
        };

        struct Geometry
        {
            math::Vector3 Center;
            glm::vec3 HalfExtents;
            glm::vec3 Scale;
            glm::quat Rotation;
        };

    public:
        ColliderEditSystem(const std::shared_ptr<ecs::World>& world, const std::shared_ptr<EditorActionStore>& actions);
        void OnUpdate() override;

    private:
        void CancelDrag();
        void CommitDrag();
        void UpdateDrag(const math::Ray& ray);
        void UpdateHandles(const render::Camera& camera, f32 x, f32 y);
        Bounds ReadBounds() const;
        Geometry ReadGeometry() const;
        bool HasCollider(ecs::Entity entity, TransformationMode mode) const;

        std::shared_ptr<EditorActionStore> _actions;
        std::shared_ptr<ecs::Filter> _controls;
        ecs::Entity _target = ecs::NULL_ENTITY;
        TransformationMode _mode = Movement;
        std::optional<Drag> _drag;
    };
}
