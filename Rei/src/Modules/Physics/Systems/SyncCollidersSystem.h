#pragma once

#include <optional>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#include "Ecs/System.h"
#include "Modules/Physics/Bodies/BodyHandle.h"
#include "Modules/Physics/Bodies/BodyMotion.h"
#include "Modules/Physics/Bodies/BodyMotionProperties.h"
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
            BodyHandle TriggerParent;
            u8 Layer = 0;
            std::optional<f32> Mass;
            BodyMotionProperties MotionProperties;
            PhysicsMaterialProperties Material;
            std::vector<ecs::Entity> CompoundMembers;
            math::Vector3 CompoundScale;

            BodyHandle GetDynamicHandle() const { return Motion == BodyMotion::Dynamic ? Handle : BodyHandle{}; }
        };

        struct CompoundGroup
        {
            std::vector<ecs::Entity> Members;
            bool GeometryDirty = false;
            bool HasTriggers = false;
        };

    public:
        explicit SyncCollidersSystem(const std::shared_ptr<ecs::World>& world);
        void OnUpdate() override;

    private:
        void Synchronize(PhysicsService& physics, ecs::Entity entity, const Collider& collider, Body& body, bool changed);
        void RefreshDynamicBodies();
        void RemoveBody(PhysicsService& physics, Body& body);
        static void SynchronizeMotionProperties(PhysicsService& physics, Body& body, const BodyMotionProperties& properties);
        static PhysicsMaterialProperties ReadMaterialProperties(const Collider& collider);
        bool ReadHierarchy(ecs::Entity entity, BodyMotion motion, ecs::Entity& root, size_t& depth, bool& changed) const;
        const Collider* FindEnabledCollider(ecs::Entity entity) const;
        void CollectCompoundMember(ecs::Entity entity, bool isTrigger);
        void FinalizeCompoundGroups();
        ecs::Entity FindCompoundRoot(ecs::Entity entity, bool& geometryDirty) const;
        void SynchronizeCompound(PhysicsService& physics, ecs::Entity entity, const CompoundGroup& group, Body& body);

        std::shared_ptr<ecs::Filter> _boxes;
        std::shared_ptr<ecs::Filter> _spheres;
        std::shared_ptr<ecs::Filter> _capsules;
        std::unordered_map<ecs::Entity, Body> _bodies;
        std::unordered_map<ecs::Entity, CompoundGroup> _compoundGroups;
        std::unordered_set<ecs::Entity> _compoundMembers;
        std::vector<ecs::Entity> _triggerEntities;
    };
}
