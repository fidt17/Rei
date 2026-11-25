#pragma once

#include <unordered_map>

#include "Ecs/System.h"
#include "Modules/Physics/Bodies/BodyHandle.h"
#include "Modules/Physics/Bodies/BodyMotion.h"
#include "Common/Math/Vector3.h"

namespace rei::physics
{
    class PhysicsService;

    class SyncBoxCollidersSystem final : public ecs::System
    {
        struct Body
        {
            BodyHandle Handle{};
            math::Vector3 HalfExtents{};
            ecs::Entity Root = ecs::NULL_ENTITY;
            BodyMotion Motion = BodyMotion::Static;
        };

    public:
        explicit SyncBoxCollidersSystem(const std::shared_ptr<ecs::World>& world);
        void OnUpdate() override;

    private:
        void Synchronize(PhysicsService& physics, ecs::Entity entity, bool colliderRemoved);
        void RemoveBody(PhysicsService& physics, Body& body);

        std::shared_ptr<ecs::Filter> _colliders;
        std::unordered_map<ecs::Entity, Body> _bodies;
    };
}
