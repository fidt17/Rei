#pragma once

#include <functional>
#include <initializer_list>
#include <memory>
#include <optional>
#include <string_view>
#include <vector>

#include "Bodies/BodyHandle.h"
#include "Bodies/BodyMotion.h"
#include "Bodies/BodyMotionProperties.h"
#include "Bodies/BodyShape.h"
#include "Bodies/BodyTransform.h"
#include "Bodies/BodyVelocity.h"
#include "Bodies/PhysicsMaterialProperties.h"
#include "Common/Math/Ray.h"
#include "Events/ColliderEvent.h"
#include "Layers/CollisionLayerConfiguration.h"
#include "PhysicsSettings.h"
#include "PhysicsSyncContext.h"
#include "Queries/BodyCastHit.h"
#include "Queries/BodyOverlapHit.h"
#include "PhysicsService.h"
#include "Queries/SimulationCastHit.h"
#include "Queries/SimulationOverlapHit.h"

namespace rei::physics { struct StaticBoxSettings; }

namespace rei::physics::internal
{
    class IPhysicsBackend;

    class PhysicsSimulation
    {
    public:
        explicit PhysicsSimulation(const PhysicsSettings& settings = {});
        explicit PhysicsSimulation(std::unique_ptr<IPhysicsBackend> backend);
        ~PhysicsSimulation();

        const PhysicsService& GetPublicService() const { return _service; }

        PhysicsSyncContext& GetSyncContext() { return _syncContext; }
        const PhysicsSyncContext& GetSyncContext() const { return _syncContext; }
        BodyHandle GetDynamicBodyHandle(ecs::Entity entity) const { return _syncContext.GetDynamicHandle(entity); }
        bool HasRenderPoses() const { return !_syncContext.GetPoseInterpolation().Empty(); }
        std::optional<BodyTransform> GetRenderPose(ecs::Entity entity) const { return _syncContext.GetPoseInterpolation().GetPose(entity); }
        void SetInterpolationAlpha(f32 alpha) { _syncContext.GetPoseInterpolation().SetAlpha(alpha); }
        void SetBodyInterpolation(ecs::Entity entity, BodyHandle body, bool enabled);

        // Returns an empty handle if the settings are invalid or the body could not be created.
        BodyHandle AddStaticBox(const StaticBoxSettings& settings);
        BodyHandle AddBox(const BodyTransform& transform, const math::Vector3& halfExtents, BodyMotion motion, u8 layer = 0);
        BodyHandle AddBox(const BodyTransform& transform, const math::Vector3& halfExtents, const math::Vector3& center, BodyMotion motion, u8 layer = 0);
        BodyHandle AddBox(const BodyTransform& transform, const math::Vector3& halfExtents, const math::Vector3& center,
            BodyMotion motion, const PhysicsMaterialProperties& material, u8 layer = 0);
        BodyHandle AddBox(const BodyTransform& transform, const math::Vector3& halfExtents, const math::Vector3& center,
            BodyMotion motion, const PhysicsMaterialProperties& material, u8 layer, std::optional<f32> mass, bool isTrigger = false);
        std::optional<BodyTransform> GetBodyTransform(BodyHandle body) const;
        BodyHandle AddBody(const BodyTransform& transform, const BodyShape& shape, BodyMotion motion,
            const PhysicsMaterialProperties& material = {}, u8 layer = 0, std::optional<f32> mass = {}, bool isTrigger = false);
        std::optional<BodyVelocity> GetBodyVelocity(BodyHandle body) const;
        bool SetBodyVelocity(BodyHandle body, const BodyVelocity& velocity);
        bool SetBodyTrigger(BodyHandle body, bool isTrigger);
        bool SetTriggerAttachment(BodyHandle trigger, BodyHandle parent, const BodyTransform& localPose = {});
        bool SetBodyLayer(BodyHandle body, u8 layer);
        const PhysicsSettings& GetSettings() const { return _settings; }
        bool Configure(const PhysicsSettings& settings, std::string_view rules);
        bool ConfigureCollisionLayers(std::string_view rules);
        u8 ResolveCollisionLayer(i32 id) const;
        bool SetBodyTransform(BodyHandle body, const BodyTransform& transform);
        bool SetKinematicTarget(BodyHandle body, const BodyTransform& transform);
        bool SetBodyMaterial(BodyHandle body, const PhysicsMaterialProperties& material);
        bool SetBodyMass(BodyHandle body, f32 mass);
        bool SetBodyMotionProperties(BodyHandle body, const BodyMotionProperties& properties);
        bool ApplyImpulse(BodyHandle body, const math::Vector3& impulse);
        bool ApplyImpulse(BodyHandle body, const math::Vector3& impulse, const math::Vector3& worldPoint);
        bool ApplyAngularImpulse(BodyHandle body, const math::Vector3& impulse);
        bool ApplyForce(BodyHandle body, const math::Vector3& force, f32 durationSeconds);
        bool ApplyForce(BodyHandle body, const math::Vector3& force, const math::Vector3& worldPoint, f32 durationSeconds);
        bool ApplyTorque(BodyHandle body, const math::Vector3& torque, f32 durationSeconds);
        bool ResetBodyMotion(BodyHandle body);
        bool SetBoxHalfExtents(BodyHandle body, const math::Vector3& halfExtents);
        bool SetBoxShape(BodyHandle body, const math::Vector3& halfExtents, const math::Vector3& center);
        bool SetBodyShape(BodyHandle body, const BodyShape& shape);
        bool RemoveBody(BodyHandle body);
        bool RemoveBody(BodyHandle body, bool triggerBecomesSolid);
        bool Step(f32 deltaSeconds);
        bool StepFixed(f32 stepSeconds, u32 steps, const std::function<void(f32)>& beforeStep = {});
        std::vector<ColliderEvent> DrainColliderEvents();

        // These queries retain native body handles for engine callers and tests.
        std::optional<SimulationCastHit> Raycast(const math::Ray& ray, f32 maxDistance) const;
        std::optional<SimulationCastHit> Raycast(const math::Ray& ray, f32 maxDistance, std::initializer_list<std::string_view> layerNames) const;
        std::vector<SimulationCastHit> RaycastAll(const math::Ray& ray, f32 maxDistance) const;
        std::vector<SimulationCastHit> RaycastAll(const math::Ray& ray, f32 maxDistance, std::initializer_list<std::string_view> layerNames) const;
        std::vector<SimulationCastHit> SphereCastAll(const math::Ray& ray, f32 radius, f32 maxDistance) const;
        std::vector<SimulationCastHit> SphereCastAll(const math::Ray& ray, f32 radius,
            f32 maxDistance, std::initializer_list<std::string_view> layerNames) const;
        std::vector<SimulationCastHit> CapsuleCastAll(const math::Ray& ray, f32 radius, f32 height, const glm::quat& rotation, f32 maxDistance) const;
        std::vector<SimulationCastHit> CapsuleCastAll(const math::Ray& ray, f32 radius, f32 height, const glm::quat& rotation,
            f32 maxDistance, std::initializer_list<std::string_view> layerNames) const;
        std::vector<SimulationCastHit> BoxCastAll(const math::Ray& ray, const math::Vector3& halfExtents, const glm::quat& rotation, f32 maxDistance) const;
        std::vector<SimulationCastHit> BoxCastAll(const math::Ray& ray, const math::Vector3& halfExtents, const glm::quat& rotation,
            f32 maxDistance, std::initializer_list<std::string_view> layerNames) const;

        std::optional<SimulationCastHit> SphereCast(const math::Ray& ray, f32 radius, f32 maxDistance) const;
        std::optional<SimulationCastHit> SphereCast(const math::Ray& ray, f32 radius, f32 maxDistance,
            std::initializer_list<std::string_view> layerNames) const;

        std::optional<SimulationCastHit> CapsuleCast(const math::Ray& ray, f32 radius, f32 height,
            const glm::quat& rotation, f32 maxDistance) const;
        std::optional<SimulationCastHit> CapsuleCast(const math::Ray& ray, f32 radius, f32 height,
            const glm::quat& rotation, f32 maxDistance, std::initializer_list<std::string_view> layerNames) const;

        std::optional<SimulationCastHit> BoxCast(const math::Ray& ray, const math::Vector3& halfExtents,
            const glm::quat& rotation, f32 maxDistance) const;
        std::optional<SimulationCastHit> BoxCast(const math::Ray& ray, const math::Vector3& halfExtents,
            const glm::quat& rotation, f32 maxDistance, std::initializer_list<std::string_view> layerNames) const;

        std::vector<SimulationOverlapHit> OverlapSphere(const math::Vector3& center, f32 radius) const;
        std::vector<SimulationOverlapHit> OverlapSphere(const math::Vector3& center, f32 radius,
            std::initializer_list<std::string_view> layerNames) const;

        std::vector<SimulationOverlapHit> OverlapCapsule(const math::Vector3& center, f32 radius, f32 height,
            const glm::quat& rotation) const;
        std::vector<SimulationOverlapHit> OverlapCapsule(const math::Vector3& center, f32 radius, f32 height,
            const glm::quat& rotation, std::initializer_list<std::string_view> layerNames) const;

        std::vector<SimulationOverlapHit> OverlapBox(const math::Vector3& center, const math::Vector3& halfExtents,
            const glm::quat& rotation) const;
        std::vector<SimulationOverlapHit> OverlapBox(const math::Vector3& center, const math::Vector3& halfExtents,
            const glm::quat& rotation, std::initializer_list<std::string_view> layerNames) const;

    private:
        std::vector<SimulationOverlapHit> OverlapSphereWithMask(const math::Vector3& center, f32 radius, std::optional<u32> layerMask) const;
        std::vector<SimulationOverlapHit> OverlapCapsuleWithMask(const math::Vector3& center, f32 radius, f32 height,
            const glm::quat& rotation, std::optional<u32> layerMask) const;
        std::vector<SimulationOverlapHit> OverlapBoxWithMask(const math::Vector3& center, const math::Vector3& halfExtents,
            const glm::quat& rotation, std::optional<u32> layerMask) const;
        std::vector<SimulationOverlapHit> ResolveOverlapEntities(const std::vector<BodyOverlapHit>& overlaps) const;
        std::vector<SimulationCastHit> ResolveCastEntities(const std::vector<BodyCastHit>& hits) const;
        std::vector<SimulationCastHit> SphereCastAllWithMask(const math::Ray& ray, f32 radius, f32 maxDistance, std::optional<u32> layerMask) const;
        std::vector<SimulationCastHit> CapsuleCastAllWithMask(const math::Ray& ray, f32 radius, f32 height, const glm::quat& rotation,
            f32 maxDistance, std::optional<u32> layerMask) const;
        std::vector<SimulationCastHit> BoxCastAllWithMask(const math::Ray& ray, const math::Vector3& halfExtents, const glm::quat& rotation,
            f32 maxDistance, std::optional<u32> layerMask) const;
        std::vector<SimulationCastHit> RaycastAllWithMask(const math::Ray& ray, f32 maxDistance, std::optional<u32> layerMask) const;
        SimulationCastHit ResolveCastEntity(const BodyCastHit& result) const;
        std::optional<SimulationCastHit> ResolveCastEntity(const std::optional<BodyCastHit>& result) const;
        std::optional<SimulationCastHit> CapsuleCastWithMask(const math::Ray& ray, f32 radius, f32 height,
            const glm::quat& rotation, f32 maxDistance, std::optional<u32> layerMask) const;
        std::optional<SimulationCastHit> BoxCastWithMask(const math::Ray& ray, const math::Vector3& halfExtents,
            const glm::quat& rotation, f32 maxDistance, std::optional<u32> layerMask) const;
        std::optional<SimulationCastHit> CastWithMask(const math::Ray& ray, f32 maxDistance, std::optional<u32> layerMask,
            std::optional<f32> sphereRadius = {}) const;

        PhysicsSettings _settings;
        std::unique_ptr<IPhysicsBackend> _backend;
        PhysicsSyncContext _syncContext;
        CollisionLayerConfiguration _collisionLayers;
        u64 _nextBodyId = 1;
        PhysicsService _service{*this};
    };

    PhysicsSimulation& GetPhysicsSimulation();
    const PhysicsSimulation* TryGetPhysicsSimulation();
}
