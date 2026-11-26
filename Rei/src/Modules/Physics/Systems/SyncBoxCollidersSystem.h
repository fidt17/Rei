#pragma once

#include <optional>
#include <unordered_map>

#include "Ecs/System.h"
#include "Modules/Physics/Bodies/BodyHandle.h"
#include "Modules/Physics/Bodies/BodyMotion.h"
#include "Modules/Physics/Bodies/PhysicsMaterialProperties.h"
#include "Common/Math/Vector3.h"

namespace rei::physics
{
    class PhysicsService;
    class PhysicsSyncContext;

    class SyncBoxCollidersSystem final : public ecs::System
    {
        struct Body
        {
            BodyHandle Handle{};
            math::Vector3 HalfExtents{};
            math::Vector3 Center{};
            ecs::Entity Root = ecs::NULL_ENTITY;
            size_t Depth = 0;
            BodyMotion Motion = BodyMotion::Static;
            std::optional<f32> Mass;
            PhysicsMaterialProperties Material;

            BodyHandle GetDynamicHandle() const { return Motion == BodyMotion::Dynamic ? Handle : BodyHandle{}; }
        };

    public:
        SyncBoxCollidersSystem(const std::shared_ptr<ecs::World>& world, const std::shared_ptr<PhysicsSyncContext>& context);
        void OnUpdate() override;

    private:
        void Synchronize(PhysicsService& physics, ecs::Entity entity, Body& body, bool changed);
        void RefreshDynamicBodies();
        void RemoveBody(PhysicsService& physics, Body& body);

        std::shared_ptr<PhysicsSyncContext> _context;
        std::shared_ptr<ecs::Filter> _colliders;
        std::unordered_map<ecs::Entity, Body> _bodies;
    };
}
