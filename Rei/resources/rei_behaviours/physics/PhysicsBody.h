#pragma once

#include <cmath>
#include <optional>

#include "Common/Math/Vector3.h"
#include "Modules/Behaviour/Behaviour.h"
#include "Modules/Physics/Bodies/BodyMotion.h"
#include "Modules/Physics/Bodies/BodyMotionProperties.h"
#include "Modules/Physics/Bodies/BodyVelocity.h"

namespace rei::physics
{
    struct BodyHandle;

    class PhysicsBody : public Behaviour
    {
        REQUIRE_COMPONENT(Transform)
        BEHAVIOUR_BODY(PhysicsBody)

        SERIALIZE BodyMotion _motion = BodyMotion::Dynamic;
        SERIALIZE bool _kinematic = false;
        SERIALIZE f32 _mass = 1.0f;
        SERIALIZE f32 _gravityFactor = BodyMotionProperties::DEFAULT_GRAVITY_FACTOR;
        SERIALIZE f32 _linearDamping = BodyMotionProperties::DEFAULT_DAMPING;
        SERIALIZE f32 _angularDamping = BodyMotionProperties::DEFAULT_DAMPING;
        SERIALIZE bool _continuousCollisionDetection = false;
        SERIALIZE bool _interpolate = false;
        SERIALIZE bool _lockPositionX = false;
        SERIALIZE bool _lockPositionY = false;
        SERIALIZE bool _lockPositionZ = false;
        SERIALIZE bool _lockRotationX = false;
        SERIALIZE bool _lockRotationY = false;
        SERIALIZE bool _lockRotationZ = false;

    public:
        REI_API BodyMotion GetMotion() const
        {
            if (_kinematic) return BodyMotion::Kinematic;
            if (GetPositionLocks().All() && GetRotationLocks().All()) return BodyMotion::Static;
            return _motion;
        }
        REI_API f32 GetMass() const { return _mass; }
        bool IsInterpolated() const { return _interpolate; }
        BodyMotionProperties GetMotionProperties() const
        {
            return {_gravityFactor, _linearDamping, _angularDamping, _continuousCollisionDetection,
                GetPositionLocks(), GetRotationLocks()};
        }
        // World-space linear (m/s) and angular (rad/s) velocity of a registered dynamic body.
        REI_API std::optional<BodyVelocity> GetVelocity() const;
        // Replaces both world-space velocities. Scheduled forces and torques continue to act.
        REI_API bool SetVelocity(const BodyVelocity& velocity) const;
        // One world-space impulse at the center of mass. Returns false until the dynamic body is registered.
        REI_API bool ApplyImpulse(const math::Vector3& impulse) const;
        // Both the impulse and its point of application are in world space.
        REI_API bool ApplyImpulse(const math::Vector3& impulse, const math::Vector3& worldPoint) const;
        // Instantly changes angular velocity using a world-space angular impulse (N·m·s).
        REI_API bool ApplyAngularImpulse(const math::Vector3& impulse) const;
        // Applies a world-space force at the center of mass for the given simulation time.
        REI_API bool ApplyForce(const math::Vector3& force, f32 durationSeconds) const;
        // The world-space point follows the body after the call. Force direction stays in world space.
        REI_API bool ApplyForce(const math::Vector3& force, const math::Vector3& worldPoint, f32 durationSeconds) const;
        // Applies a world-space torque (N·m) for the given simulation time.
        REI_API bool ApplyTorque(const math::Vector3& torque, f32 durationSeconds) const;
        // Clears linear and angular velocities and accumulated forces and torque.
        REI_API bool ResetMotion() const;

        void AfterREI_SET() override
        {
            if (!std::isnormal(_mass) || _mass <= 0.0f) _mass = 1.0f;
            if (_motion != BodyMotion::Static && _motion != BodyMotion::Dynamic) _motion = BodyMotion::Dynamic;
            if (!std::isfinite(_gravityFactor)) _gravityFactor = BodyMotionProperties::DEFAULT_GRAVITY_FACTOR;
            if (!BodyMotionProperties::IsValidDamping(_linearDamping)) _linearDamping = BodyMotionProperties::DEFAULT_DAMPING;
            if (!BodyMotionProperties::IsValidDamping(_angularDamping)) _angularDamping = BodyMotionProperties::DEFAULT_DAMPING;
        }

    private:
        AxisLocks GetPositionLocks() const { return {_lockPositionX, _lockPositionY, _lockPositionZ}; }
        AxisLocks GetRotationLocks() const { return {_lockRotationX, _lockRotationY, _lockRotationZ}; }
        BodyHandle GetDynamicHandle() const;
    };
}

EXPORT_COMPONENT(rei::physics::PhysicsBody)
