#pragma once

#include <set>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#include "Contacts/JoltCollisionListener.h"
#include "Contacts/JoltSimShapeFilter.h"
#include "Modules/Physics/Backend/IPhysicsBackend.h"
#include "Modules/Physics/PhysicsSettings.h"

#include <Jolt/Core/JobSystemSingleThreaded.h>
#include <Jolt/Core/TempAllocator.h>
#include <Jolt/Physics/Collision/BroadPhase/BroadPhaseLayerInterfaceTable.h>
#include <Jolt/Physics/Collision/ObjectLayerPairFilterTable.h>
#include <Jolt/Physics/PhysicsSystem.h>

namespace rei::physics::internal
{
    class JoltPhysicsBackend final : public IPhysicsBackend
    {
        struct Body
        {
            JPH::BodyID Id;
            std::optional<f32> Mass;
            std::shared_ptr<u8> CompoundLayer;
            bool ContinuousCollisionDetection = false;
        };

        struct Trigger
        {
            JPH::BodyID Id;
            BodyHandle Parent;
            BodyTransform LocalPose;
        };

        struct ScheduledForce
        {
            JPH::BodyID Body;
            JPH::Vec3 Force;
            f64 RemainingSeconds;
            std::optional<JPH::RVec3> LocalPoint;
        };

        struct ScheduledTorque
        {
            JPH::BodyID Body;
            JPH::Vec3 Torque;
            f64 RemainingSeconds;
        };

        static constexpr u32 BROAD_PHASE_LAYER_COUNT = 1;
        static constexpr u32 TEMP_STORAGE_BYTES = 1024 * 1024;

    public:
        explicit JoltPhysicsBackend(const PhysicsSettings& settings);

        BodyOperationStatus AddBody(const BodyHandle body, const BodyTransform& transform, const BodyShape& geometry,
            const BodyMotion motion, const u8 layer, const PhysicsMaterialProperties& material,
            const std::optional<f32> mass, const bool isTrigger) override;

        std::optional<BodyTransform> GetBodyTransform(const BodyHandle body) const override;

        std::optional<BodyVelocity> GetBodyVelocity(const BodyHandle body) const override;

        BodyOperationStatus SetBodyVelocity(const BodyHandle body, const BodyVelocity& velocity) override;

        BodyOperationStatus SetBodyTrigger(const BodyHandle body, const bool isTrigger) override;
        BodyOperationStatus SetTriggerAttachment(BodyHandle trigger, BodyHandle parent, const BodyTransform& localPose) override;

        BodyOperationStatus SetBodyLayer(const BodyHandle body, const u8 layer) override;

        void DisableLayerPair(const u8 first, const u8 second) override;

        BodyOperationStatus SetBodyTransform(const BodyHandle body, const BodyTransform& transform) override;
        BodyOperationStatus SetKinematicTarget(BodyHandle body, const BodyTransform& transform) override;

        BodyOperationStatus SetBoxShape(const BodyHandle body, const math::Vector3& halfExtents,
            const std::optional<math::Vector3>& center) override;

        BodyOperationStatus SetBodyShape(const BodyHandle body, const BodyShape& geometry) override;

        BodyOperationStatus SetBodyMaterial(const BodyHandle body, const PhysicsMaterialProperties& material) override;

        BodyOperationStatus SetBodyMass(const BodyHandle body, const f32 mass) override;
        BodyOperationStatus SetBodyMotionProperties(BodyHandle body, const BodyMotionProperties& properties) override;

        BodyOperationStatus ApplyImpulse(const BodyHandle body, const math::Vector3& impulse,
            const std::optional<math::Vector3>& worldPoint) override;

        BodyOperationStatus ApplyAngularImpulse(const BodyHandle body, const math::Vector3& impulse) override;

        BodyOperationStatus ApplyForce(const BodyHandle body, const math::Vector3& force, const f32 durationSeconds,
            const std::optional<math::Vector3>& worldPoint) override;

        BodyOperationStatus ApplyTorque(const BodyHandle body, const math::Vector3& torque, const f32 durationSeconds) override;

        BodyOperationStatus ResetBodyMotion(const BodyHandle body) override;

        BodyOperationStatus RemoveBody(BodyHandle body, bool triggerBecomesSolid) override;

        bool Step(const f32 deltaSeconds) override;
        void PrepareKinematicMotion(f32 stepSpan) override;

        std::vector<ColliderEvent> DrainColliderEvents() override;

        std::vector<BodyOverlapHit> OverlapSphere(const math::Vector3& center, f32 radius, std::optional<u32> layerMask) const override;
        std::vector<BodyOverlapHit> OverlapCapsule(const math::Vector3& center, f32 radius, f32 cylinderHalfHeight,
            const glm::quat& rotation, std::optional<u32> layerMask) const override;
        std::vector<BodyOverlapHit> OverlapBox(const math::Vector3& center, const math::Vector3& halfExtents,
            const glm::quat& rotation, std::optional<u32> layerMask) const override;
        std::optional<BodyCastHit> SphereCast(const math::Ray& ray, f32 radius, f32 maxDistance, std::optional<u32> layerMask) const override;
        std::optional<BodyCastHit> CapsuleCast(const math::Ray& ray, f32 radius, f32 cylinderHalfHeight,
            const glm::quat& rotation, f32 maxDistance, std::optional<u32> layerMask) const override;
        std::optional<BodyCastHit> BoxCast(const math::Ray& ray, const math::Vector3& halfExtents,
            const glm::quat& rotation, f32 maxDistance, std::optional<u32> layerMask) const override;
        std::optional<BodyCastHit> Raycast(const math::Ray& ray, f32 maxDistance, std::optional<u32> layerMask) const override;
        std::vector<BodyCastHit> RaycastAll(const math::Ray& ray, f32 maxDistance, std::optional<u32> layerMask) const override;
        std::vector<BodyCastHit> BoxCastAll(const math::Ray& ray, const math::Vector3& halfExtents, const glm::quat& rotation,
            f32 maxDistance, std::optional<u32> layerMask) const override;
        std::vector<BodyCastHit> CapsuleCastAll(const math::Ray& ray, f32 radius, f32 cylinderHalfHeight, const glm::quat& rotation,
            f32 maxDistance, std::optional<u32> layerMask) const override;
        std::vector<BodyCastHit> SphereCastAll(const math::Ray& ray, f32 radius,
            f32 maxDistance, std::optional<u32> layerMask) const override;

    private:
        void WakeContactPartner(const ColliderPair& pair, BodyHandle body);
        void RemovePairs(std::set<ColliderPair>& pairs, BodyHandle body, ColliderEventKind kind, bool wakePartner);

        void RemoveMissingShapePairs(BodyHandle body, const CompoundShape* shape);

        void UpdatePairs(std::set<ColliderPair>& previous, std::set<ColliderPair>& current, const ColliderEventKind kind);

        void CollectOverlaps(const JPH::BodyID id, JPH::CollideShapeCollector& hits, const f32 separation = 0.0f) const;

        void RetainSleepingCollisions(std::set<ColliderPair>& current);

        void UpdateTriggerTransform(const Trigger& trigger);
        void CollectTriggerEvents();

        void ApplyScheduledLoads(f32 deltaSeconds);
        static f32 ConsumeStepFraction(f64& remainingSeconds, const f32 deltaSeconds);

        void RemoveScheduledLoads(const JPH::BodyID id);

        BodyOperationStatus ApplyMass(Body& body, const f32 mass);
        static bool ApplyAxisLocks(JPH::Body& native, const Body& body, const BodyMotionProperties& properties);
        void ApplyMotionQuality(const Body& body, const JPH::Shape& shape);

        BodyOperationStatus ReplaceShape(const BodyHandle body, Body& native, const BodyShape& geometry);

        static JPH::ShapeSettings::ShapeResult CreateShape(const BodyShape& geometry, const std::shared_ptr<u8>& compoundLayer);

        static JPH::ShapeSettings::ShapeResult CreateCenteredShape(const BoxShape& shape);

        static JPH::ShapeSettings::ShapeResult CreateCenteredShape(const SphereShape& shape);
        static JPH::ShapeSettings::ShapeResult CreateCenteredShape(const CapsuleShape& shape);
        static JPH::ShapeSettings::ShapeResult CreateCompoundShape(const CompoundShape& shape, const std::shared_ptr<u8>& layer);

        std::optional<BodyCastHit> CastShape(const math::Ray& ray, const JPH::Shape& shape, const glm::quat& rotation,
            f32 maxDistance, std::optional<u32> layerMask) const;
        std::vector<BodyCastHit> CastShapeAll(const math::Ray& ray, const JPH::Shape& shape, const glm::quat& rotation,
            f32 maxDistance, std::optional<u32> layerMask) const;
        std::vector<BodyOverlapHit> OverlapShape(const math::Vector3& center, const JPH::Shape& shape, const glm::quat& rotation,
            std::optional<u32> layerMask) const;

        const u32 _objectLayerCount;
        JPH::BroadPhaseLayerInterfaceTable _broadPhaseLayers;
        JPH::ObjectLayerPairFilterTable _layerPairs;
        JPH::ObjectVsBroadPhaseLayerFilter _broadPhaseFilter;
        JPH::TempAllocatorImplWithMallocFallback _tempStorage{TEMP_STORAGE_BYTES};
        JPH::JobSystemSingleThreaded _jobs{JPH::cMaxPhysicsJobs};
        JoltCollisionListener _collisionListener;
        JoltSimShapeFilter _simShapeFilter;
        JPH::PhysicsSystem _world;
        std::unordered_map<u64, Body> _bodies;
        std::unordered_map<u64, std::optional<BodyTransform>> _kinematicTargets;
        std::unordered_map<u64, Trigger> _triggers;
        std::set<ColliderPair> _triggerPairs;
        std::set<ColliderPair> _collisionPairs;
        std::unordered_set<u64> _movedBodies;
        std::vector<ColliderEvent> _colliderEvents;
        std::vector<ScheduledForce> _forces;
        std::vector<ScheduledTorque> _torques;
    };
}
