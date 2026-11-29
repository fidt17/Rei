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
    namespace internal { class PhysicsSimulation; }
    class Collider;
    struct BodyTransform;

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
            bool ColliderCollected = false;
            BodyHandle TriggerParent;
            u8 Layer = 0;
            std::optional<f32> Mass;
            BodyMotionProperties MotionProperties;
            PhysicsMaterialProperties Material;
            std::vector<ecs::Entity> CompoundMembers;
            math::Vector3 CompoundScale;

            BodyHandle GetDynamicHandle() const { return Motion == BodyMotion::Dynamic ? Handle : BodyHandle{}; }
        };

        struct ColliderCandidate
        {
            ecs::Entity Entity;
            const Collider* Component;
        };

        struct CompoundGroup
        {
            std::vector<ecs::Entity> Members;
            bool GeometryDirty = false;
            bool HasTriggers = false;
        };

        struct RetiredBodies
        {
            bool Any = false;
            bool Dynamic = false;
        };

        struct TriggerAttachment
        {
            ecs::Entity Root = ecs::NULL_ENTITY;
            BodyHandle Parent;
        };

        struct CompoundGeometry;

    public:
        explicit SyncCollidersSystem(const std::shared_ptr<ecs::World>& world);
        void OnUpdate() override;

    private:
        void SynchronizeStandalone(internal::PhysicsSimulation& physics, ecs::Entity entity, const Collider& collider, Body& body, bool changed);
        void CollectColliderGroups();
        template <typename Visitor> void VisitEnabledColliders(const Visitor& visitor) const;
        RetiredBodies RetireMissingBodies(internal::PhysicsSimulation& physics);
        bool SynchronizeBodies(internal::PhysicsSimulation& physics, bool removed, bool isPlay);
        template <typename Update>
        bool SynchronizeBody(internal::PhysicsSimulation& physics, ecs::Entity entity, bool removed, bool isPlay, const Update& update);
        void SynchronizeInterpolation(internal::PhysicsSimulation& physics, ecs::Entity entity, const Body& body, bool isPlay) const;
        void RefreshDynamicBodies(internal::PhysicsSimulation& physics);
        void RemoveBody(internal::PhysicsSimulation& physics, Body& body);
        static void SynchronizeMotionProperties(internal::PhysicsSimulation& physics, Body& body, const BodyMotionProperties& properties);
        static PhysicsMaterialProperties ReadMaterialProperties(const Collider& collider);
        static bool ApplyBodyPose(internal::PhysicsSimulation& physics, const Body& body, const BodyTransform& pose);
        TriggerAttachment FindTriggerAttachment(ecs::Entity entity, ecs::Entity parent, bool& changed) const;
        bool SynchronizeAttachment(internal::PhysicsSimulation& physics, Body& body, const TriggerAttachment& attachment, const BodyTransform& pose) const;
        bool ReadHierarchy(ecs::Entity entity, BodyMotion motion, ecs::Entity& root, size_t& depth, bool& changed) const;
        const Collider* FindEnabledCollider(ecs::Entity entity) const;
        void CollectCompoundMember(ecs::Entity entity, bool isTrigger);
        void FinalizeCompoundGroups();
        ecs::Entity FindCompoundRoot(ecs::Entity entity, bool& geometryDirty) const;
        void SynchronizeCompound(internal::PhysicsSimulation& physics, ecs::Entity entity, const CompoundGroup& group, Body& body);
        bool CompoundMaterialsChanged(const CompoundGroup& group, const CompoundShape& previous) const;
        void BuildCompoundGeometry(internal::PhysicsSimulation& physics, const CompoundGroup& group, BodyHandle handle,
            const BodyTransform& pose, CompoundGeometry& geometry) const;

        std::shared_ptr<ecs::Filter> _boxes;
        std::shared_ptr<ecs::Filter> _spheres;
        std::shared_ptr<ecs::Filter> _capsules;
        std::unordered_map<ecs::Entity, Body> _bodies;
        std::unordered_map<ecs::Entity, CompoundGroup> _compoundGroups;
        std::unordered_set<ecs::Entity> _compoundMembers;
        std::vector<ColliderCandidate> _solidColliders;
        std::vector<ColliderCandidate> _triggerColliders;
    };
}
