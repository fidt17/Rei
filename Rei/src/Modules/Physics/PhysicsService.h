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
#include "Queries/OverlapHit.h"
#include "Queries/RaycastHit.h"

namespace rei::physics
{
    namespace internal { class IPhysicsBackend; }
    struct StaticBoxSettings;

    class PhysicsService
    {
    public:
        explicit PhysicsService(const PhysicsSettings& settings = {});
        explicit PhysicsService(std::unique_ptr<internal::IPhysicsBackend> backend);
        ~PhysicsService();

        PhysicsSyncContext& GetSyncContext() { return _syncContext; }
        const PhysicsSyncContext& GetSyncContext() const { return _syncContext; }
        BodyHandle GetDynamicBodyHandle(ecs::Entity entity) const { return _syncContext.GetDynamicHandle(entity); }
        bool HasRenderPoses() const { return !_syncContext.GetPoseInterpolation().Empty(); }
        std::optional<BodyTransform> GetRenderPose(ecs::Entity entity) const { return _syncContext.GetPoseInterpolation().GetPose(entity); }
        void SetInterpolationAlpha(f32 alpha) { _syncContext.GetPoseInterpolation().SetAlpha(alpha); }
        void SetBodyInterpolation(ecs::Entity entity, BodyHandle body, bool enabled);

        // Returns an empty handle if the settings are invalid or the body could not be created.
        REI_API BodyHandle AddStaticBox(const StaticBoxSettings& settings);
        REI_API BodyHandle AddBox(const BodyTransform& transform, const math::Vector3& halfExtents, BodyMotion motion, u8 layer = 0);
        REI_API BodyHandle AddBox(const BodyTransform& transform, const math::Vector3& halfExtents, const math::Vector3& center, BodyMotion motion, u8 layer = 0);
        REI_API BodyHandle AddBox(const BodyTransform& transform, const math::Vector3& halfExtents, const math::Vector3& center,
            BodyMotion motion, const PhysicsMaterialProperties& material, u8 layer = 0);
        REI_API BodyHandle AddBox(const BodyTransform& transform, const math::Vector3& halfExtents, const math::Vector3& center,
            BodyMotion motion, const PhysicsMaterialProperties& material, u8 layer, std::optional<f32> mass, bool isTrigger = false);
        REI_API std::optional<BodyTransform> GetBodyTransform(BodyHandle body) const;
        REI_API BodyHandle AddBody(const BodyTransform& transform, const BodyShape& shape, BodyMotion motion,
            const PhysicsMaterialProperties& material = {}, u8 layer = 0, std::optional<f32> mass = {}, bool isTrigger = false);
        REI_API std::optional<BodyVelocity> GetBodyVelocity(BodyHandle body) const;
        REI_API bool SetBodyVelocity(BodyHandle body, const BodyVelocity& velocity);
        REI_API bool SetBodyTrigger(BodyHandle body, bool isTrigger);
        bool SetTriggerAttachment(BodyHandle trigger, BodyHandle parent, const BodyTransform& localPose = {});
        REI_API bool SetBodyLayer(BodyHandle body, u8 layer);
        const PhysicsSettings& GetSettings() const { return _settings; }
        REI_API bool Configure(const PhysicsSettings& settings, std::string_view rules);
        REI_API bool ConfigureCollisionLayers(std::string_view rules);
        REI_API u8 ResolveCollisionLayer(i32 id) const;
        REI_API bool SetBodyTransform(BodyHandle body, const BodyTransform& transform);
        REI_API bool SetKinematicTarget(BodyHandle body, const BodyTransform& transform);
        REI_API bool SetBodyMaterial(BodyHandle body, const PhysicsMaterialProperties& material);
        REI_API bool SetBodyMass(BodyHandle body, f32 mass);
        REI_API bool SetBodyMotionProperties(BodyHandle body, const BodyMotionProperties& properties);
        REI_API bool ApplyImpulse(BodyHandle body, const math::Vector3& impulse);
        REI_API bool ApplyImpulse(BodyHandle body, const math::Vector3& impulse, const math::Vector3& worldPoint);
        REI_API bool ApplyAngularImpulse(BodyHandle body, const math::Vector3& impulse);
        REI_API bool ApplyForce(BodyHandle body, const math::Vector3& force, f32 durationSeconds);
        REI_API bool ApplyForce(BodyHandle body, const math::Vector3& force, const math::Vector3& worldPoint, f32 durationSeconds);
        REI_API bool ApplyTorque(BodyHandle body, const math::Vector3& torque, f32 durationSeconds);
        REI_API bool ResetBodyMotion(BodyHandle body);
        REI_API bool SetBoxHalfExtents(BodyHandle body, const math::Vector3& halfExtents);
        REI_API bool SetBoxShape(BodyHandle body, const math::Vector3& halfExtents, const math::Vector3& center);
        REI_API bool SetBodyShape(BodyHandle body, const BodyShape& shape);
        REI_API bool RemoveBody(BodyHandle body);
        bool RemoveBody(BodyHandle body, bool triggerBecomesSolid);
        REI_API bool Step(f32 deltaSeconds);
        bool StepFixed(f32 stepSeconds, u32 steps, const std::function<void(f32)>& beforeStep = {});
        REI_API std::vector<ColliderEvent> DrainColliderEvents();

        // Returns the nearest hit within maxDistance in world units. Direction need not be normalized.
        // By default, skips Ignore Raycast. Explicit names match project layers exactly. Unknown names are ignored.
        // A ray starting inside a box hits at its origin. A miss or invalid input returns no hit.
        REI_API std::optional<RaycastHit> Raycast(const math::Ray& ray, f32 maxDistance) const;
        REI_API std::optional<RaycastHit> Raycast(const math::Ray& ray, f32 maxDistance, std::initializer_list<std::string_view> layerNames) const;
        // All hits in ascending distance, including separate hits on shapes of the same body.
        REI_API std::vector<RaycastHit> RaycastAll(const math::Ray& ray, f32 maxDistance) const;
        REI_API std::vector<RaycastHit> RaycastAll(const math::Ray& ray, f32 maxDistance, std::initializer_list<std::string_view> layerNames) const;
        REI_API std::vector<CastHit> SphereCastAll(const math::Ray& ray, f32 radius, f32 maxDistance) const;
        REI_API std::vector<CastHit> SphereCastAll(const math::Ray& ray, f32 radius,
            f32 maxDistance, std::initializer_list<std::string_view> layerNames) const;
        REI_API std::vector<CastHit> CapsuleCastAll(const math::Ray& ray, f32 radius, f32 height, const glm::quat& rotation, f32 maxDistance) const;
        REI_API std::vector<CastHit> CapsuleCastAll(const math::Ray& ray, f32 radius, f32 height, const glm::quat& rotation,
            f32 maxDistance, std::initializer_list<std::string_view> layerNames) const;
        REI_API std::vector<CastHit> BoxCastAll(const math::Ray& ray, const math::Vector3& halfExtents, const glm::quat& rotation, f32 maxDistance) const;
        REI_API std::vector<CastHit> BoxCastAll(const math::Ray& ray, const math::Vector3& halfExtents, const glm::quat& rotation,
            f32 maxDistance, std::initializer_list<std::string_view> layerNames) const;

        // Position is on the hit collider. Distance is how far the sphere's center travels, or zero for an initial overlap.
        REI_API std::optional<CastHit> SphereCast(const math::Ray& ray, f32 radius, f32 maxDistance) const;
        REI_API std::optional<CastHit> SphereCast(const math::Ray& ray, f32 radius, f32 maxDistance,
            std::initializer_list<std::string_view> layerNames) const;

        // Origin is the capsule center. Rotation orients its local Y axis. Height includes both caps.
        // Returns the nearest hit with the same layer and distance rules as SphereCast.
        REI_API std::optional<CastHit> CapsuleCast(const math::Ray& ray, f32 radius, f32 height,
            const glm::quat& rotation, f32 maxDistance) const;
        REI_API std::optional<CastHit> CapsuleCast(const math::Ray& ray, f32 radius, f32 height,
            const glm::quat& rotation, f32 maxDistance, std::initializer_list<std::string_view> layerNames) const;

        // Origin is the box center. Half extents are local. Orientation stays fixed over the sweep.
        // Layer and distance rules match SphereCast.
        REI_API std::optional<CastHit> BoxCast(const math::Ray& ray, const math::Vector3& halfExtents,
            const glm::quat& rotation, f32 maxDistance) const;
        REI_API std::optional<CastHit> BoxCast(const math::Ray& ray, const math::Vector3& halfExtents,
            const glm::quat& rotation, f32 maxDistance, std::initializer_list<std::string_view> layerNames) const;

        // Returns each overlapping collider once. Colliders of the same body can appear separately.
        // Without a layer list, checks all layers.
        REI_API std::vector<OverlapHit> OverlapSphere(const math::Vector3& center, f32 radius) const;
        REI_API std::vector<OverlapHit> OverlapSphere(const math::Vector3& center, f32 radius,
            std::initializer_list<std::string_view> layerNames) const;

        // Height includes both caps. Rotation orients the local Y axis. Layer rules match OverlapSphere.
        REI_API std::vector<OverlapHit> OverlapCapsule(const math::Vector3& center, f32 radius, f32 height,
            const glm::quat& rotation) const;
        REI_API std::vector<OverlapHit> OverlapCapsule(const math::Vector3& center, f32 radius, f32 height,
            const glm::quat& rotation, std::initializer_list<std::string_view> layerNames) const;

        // Half extents are local. Layer rules match OverlapSphere.
        REI_API std::vector<OverlapHit> OverlapBox(const math::Vector3& center, const math::Vector3& halfExtents,
            const glm::quat& rotation) const;
        REI_API std::vector<OverlapHit> OverlapBox(const math::Vector3& center, const math::Vector3& halfExtents,
            const glm::quat& rotation, std::initializer_list<std::string_view> layerNames) const;

    private:
        std::vector<OverlapHit> OverlapSphereWithMask(const math::Vector3& center, f32 radius, std::optional<u32> layerMask) const;
        std::vector<OverlapHit> OverlapCapsuleWithMask(const math::Vector3& center, f32 radius, f32 height,
            const glm::quat& rotation, std::optional<u32> layerMask) const;
        std::vector<OverlapHit> OverlapBoxWithMask(const math::Vector3& center, const math::Vector3& halfExtents,
            const glm::quat& rotation, std::optional<u32> layerMask) const;
        std::vector<OverlapHit> ResolveOverlapEntities(const std::vector<internal::BodyOverlapHit>& overlaps) const;
        std::vector<CastHit> ResolveCastEntities(const std::vector<internal::BodyCastHit>& hits) const;
        std::vector<CastHit> SphereCastAllWithMask(const math::Ray& ray, f32 radius, f32 maxDistance, std::optional<u32> layerMask) const;
        std::vector<CastHit> CapsuleCastAllWithMask(const math::Ray& ray, f32 radius, f32 height, const glm::quat& rotation,
            f32 maxDistance, std::optional<u32> layerMask) const;
        std::vector<CastHit> BoxCastAllWithMask(const math::Ray& ray, const math::Vector3& halfExtents, const glm::quat& rotation,
            f32 maxDistance, std::optional<u32> layerMask) const;
        std::vector<RaycastHit> RaycastAllWithMask(const math::Ray& ray, f32 maxDistance, std::optional<u32> layerMask) const;
        CastHit ResolveCastEntity(const internal::BodyCastHit& result) const;
        std::optional<CastHit> ResolveCastEntity(const std::optional<internal::BodyCastHit>& result) const;
        std::optional<CastHit> CapsuleCastWithMask(const math::Ray& ray, f32 radius, f32 height,
            const glm::quat& rotation, f32 maxDistance, std::optional<u32> layerMask) const;
        std::optional<CastHit> BoxCastWithMask(const math::Ray& ray, const math::Vector3& halfExtents,
            const glm::quat& rotation, f32 maxDistance, std::optional<u32> layerMask) const;
        std::optional<CastHit> CastWithMask(const math::Ray& ray, f32 maxDistance, std::optional<u32> layerMask,
            std::optional<f32> sphereRadius = {}) const;

        PhysicsSettings _settings;
        std::unique_ptr<internal::IPhysicsBackend> _backend;
        PhysicsSyncContext _syncContext;
        CollisionLayerConfiguration _collisionLayers;
        u64 _nextBodyId = 1;
    };
}
