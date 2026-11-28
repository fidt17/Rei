#pragma once

#include <optional>
#include <vector>

#include "Common/Math/Ray.h"
#include "Modules/Physics/Bodies/BodyHandle.h"
#include "Modules/Physics/Bodies/BodyMotion.h"
#include "Modules/Physics/Bodies/BodyMotionProperties.h"
#include "Modules/Physics/Bodies/BodyShape.h"
#include "Modules/Physics/Bodies/BodyTransform.h"
#include "Modules/Physics/Bodies/BodyVelocity.h"
#include "Modules/Physics/Bodies/PhysicsMaterialProperties.h"
#include "Modules/Physics/Events/ColliderEvent.h"
#include "Modules/Physics/Queries/BodyCastHit.h"
#include "Modules/Physics/Queries/BodyOverlapHit.h"

namespace rei::physics::internal
{
    enum class BodyOperationStatus
    {
        Success,
        InvalidHandle,
        InvalidLayer,
        CapacityExceeded,
        BackendFailure
    };

    class IPhysicsBackend
    {
    public:
        virtual ~IPhysicsBackend() = default;

        // The service assigns handles and validates geometry before dispatch.
        virtual BodyOperationStatus AddBody(BodyHandle body, const BodyTransform& transform, const BodyShape& shape,
            BodyMotion motion, u8 layer, const PhysicsMaterialProperties& material, std::optional<f32> mass, bool isTrigger) = 0;
        virtual std::optional<BodyTransform> GetBodyTransform(BodyHandle body) const = 0;
        virtual std::optional<BodyVelocity> GetBodyVelocity(BodyHandle body) const = 0;
        virtual BodyOperationStatus SetBodyVelocity(BodyHandle body, const BodyVelocity& velocity) = 0;
        virtual BodyOperationStatus SetBodyTrigger(BodyHandle body, bool isTrigger) = 0;
        virtual BodyOperationStatus SetTriggerAttachment(BodyHandle trigger, BodyHandle parent, const BodyTransform& localPose) = 0;
        virtual BodyOperationStatus SetBodyLayer(BodyHandle body, u8 layer) = 0;
        virtual void DisableLayerPair(u8 first, u8 second) = 0;
        virtual BodyOperationStatus SetBodyTransform(BodyHandle body, const BodyTransform& transform) = 0;
        virtual BodyOperationStatus SetKinematicTarget(BodyHandle body, const BodyTransform& transform) = 0;
        virtual BodyOperationStatus SetBodyMaterial(BodyHandle body, const PhysicsMaterialProperties& material) = 0;
        virtual BodyOperationStatus SetBodyMass(BodyHandle body, f32 mass) = 0;
        virtual BodyOperationStatus SetBodyMotionProperties(BodyHandle body, const BodyMotionProperties& properties) = 0;
        virtual BodyOperationStatus ApplyImpulse(BodyHandle body, const math::Vector3& impulse, const std::optional<math::Vector3>& worldPoint) = 0;
        virtual BodyOperationStatus ApplyAngularImpulse(BodyHandle body, const math::Vector3& impulse) = 0;
        virtual BodyOperationStatus ApplyForce(BodyHandle body, const math::Vector3& force, f32 durationSeconds,
            const std::optional<math::Vector3>& worldPoint) = 0;
        virtual BodyOperationStatus ApplyTorque(BodyHandle body, const math::Vector3& torque, f32 durationSeconds) = 0;
        virtual BodyOperationStatus ResetBodyMotion(BodyHandle body) = 0;
        virtual BodyOperationStatus SetBoxShape(BodyHandle body, const math::Vector3& halfExtents, const std::optional<math::Vector3>& center) = 0;
        virtual BodyOperationStatus SetBodyShape(BodyHandle body, const BodyShape& shape) = 0;
        virtual BodyOperationStatus RemoveBody(BodyHandle body, bool triggerBecomesSolid = false) = 0;
        virtual bool Step(f32 deltaSeconds) = 0;
        virtual void PrepareKinematicMotion(f32 stepSpan) = 0;
        virtual std::vector<ColliderEvent> DrainColliderEvents() = 0;

        virtual std::vector<BodyOverlapHit> OverlapSphere(const math::Vector3& center, f32 radius, std::optional<u32> layerMask) const = 0;
        virtual std::vector<BodyOverlapHit> OverlapCapsule(const math::Vector3& center, f32 radius, f32 cylinderHalfHeight,
            const glm::quat& rotation, std::optional<u32> layerMask) const = 0;
        virtual std::vector<BodyOverlapHit> OverlapBox(const math::Vector3& center, const math::Vector3& halfExtents,
            const glm::quat& rotation, std::optional<u32> layerMask) const = 0;
        virtual std::optional<BodyCastHit> SphereCast(const math::Ray& ray, f32 radius, f32 maxDistance, std::optional<u32> layerMask) const = 0;
        virtual std::optional<BodyCastHit> CapsuleCast(const math::Ray& ray, f32 radius, f32 cylinderHalfHeight,
            const glm::quat& rotation, f32 maxDistance, std::optional<u32> layerMask) const = 0;
        virtual std::optional<BodyCastHit> BoxCast(const math::Ray& ray, const math::Vector3& halfExtents,
            const glm::quat& rotation, f32 maxDistance, std::optional<u32> layerMask) const = 0;
        virtual std::optional<BodyCastHit> Raycast(const math::Ray& ray, f32 maxDistance, std::optional<u32> layerMask) const = 0;
        virtual std::vector<BodyCastHit> RaycastAll(const math::Ray& ray, f32 maxDistance, std::optional<u32> layerMask) const = 0;
        virtual std::vector<BodyCastHit> BoxCastAll(const math::Ray& ray, const math::Vector3& halfExtents, const glm::quat& rotation,
            f32 maxDistance, std::optional<u32> layerMask) const = 0;
        virtual std::vector<BodyCastHit> CapsuleCastAll(const math::Ray& ray, f32 radius, f32 cylinderHalfHeight, const glm::quat& rotation,
            f32 maxDistance, std::optional<u32> layerMask) const = 0;
        virtual std::vector<BodyCastHit> SphereCastAll(const math::Ray& ray, f32 radius,
            f32 maxDistance, std::optional<u32> layerMask) const = 0;
    };
}
