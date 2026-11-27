#pragma once

#include <optional>
#include <unordered_map>

#include "Ecs/System.h"
#include "Modules/Physics/Bodies/BodyHandle.h"
#include "Modules/Physics/Bodies/BodyMotion.h"
#include "Modules/Physics/Bodies/BodyShape.h"
#include "Modules/Physics/Bodies/PhysicsMaterialProperties.h"

namespace rei::physics
{
    class PhysicsService;
    class Collider;

    class SyncCollidersSystem final : public ecs::System
    {
        struct Body
        {
            BodyHandle Handle{};
            BodyShape Shape{};
            i32 ColliderId = -1;
            ecs::Entity Root = ecs::NULL_ENTITY;
            size_t Depth = 0;
            BodyMotion Motion = BodyMotion::Static;
            bool IsTrigger = false;
            u8 Layer = 0;
            std::optional<f32> Mass;
            PhysicsMaterialProperties Material;

            BodyHandle GetDynamicHandle() const { return Motion == BodyMotion::Dynamic ? Handle : BodyHandle{}; }
        };

    public:
        explicit SyncCollidersSystem(const std::shared_ptr<ecs::World>& world);
        void OnUpdate() override;

    private:
        void Synchronize(PhysicsService& physics, ecs::Entity entity, const Collider& collider, Body& body, bool changed);
        void RefreshDynamicBodies();
        void RemoveBody(PhysicsService& physics, Body& body);

        std::shared_ptr<ecs::Filter> _boxes;
        std::shared_ptr<ecs::Filter> _spheres;
        std::shared_ptr<ecs::Filter> _capsules;
        std::unordered_map<ecs::Entity, Body> _bodies;
    };
}
