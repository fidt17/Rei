#include "pch.h"
#include "PhysicsSimulation.h"
#include "PhysicsValidation.h"

#include "Backend/IPhysicsBackend.h"

namespace rei::physics::internal
{
    namespace
    {
        bool IsNonZeroAndFinite(const math::Vector3& vector)
        {
            return IsFinite(vector) && (vector.x != 0.0f || vector.y != 0.0f || vector.z != 0.0f);
        }

        bool IsValidTimedVector(const math::Vector3& vector, const f32 durationSeconds)
        {
            return IsNonZeroAndFinite(vector) && std::isfinite(durationSeconds) && durationSeconds > 0.0f;
        }
    }

    std::optional<BodyVelocity> PhysicsSimulation::GetBodyVelocity(const BodyHandle body) const
    {
        return _backend->GetBodyVelocity(body);
    }

    bool PhysicsSimulation::SetBodyVelocity(const BodyHandle body, const BodyVelocity& velocity)
    {
        if (!IsFinite(velocity.Linear) || !IsFinite(velocity.Angular)) return false;
        return _backend->SetBodyVelocity(body, velocity) == internal::BodyOperationStatus::Success;
    }

    bool PhysicsSimulation::ApplyImpulse(const BodyHandle body, const math::Vector3& impulse)
    {
        if (!IsNonZeroAndFinite(impulse)) return false;
        return _backend->ApplyImpulse(body, impulse, std::nullopt) == internal::BodyOperationStatus::Success;
    }

    bool PhysicsSimulation::ApplyImpulse(const BodyHandle body, const math::Vector3& impulse, const math::Vector3& worldPoint)
    {
        if (!IsNonZeroAndFinite(impulse) || !IsFinite(worldPoint)) return false;
        return _backend->ApplyImpulse(body, impulse, worldPoint) == internal::BodyOperationStatus::Success;
    }

    bool PhysicsSimulation::ApplyAngularImpulse(const BodyHandle body, const math::Vector3& impulse)
    {
        if (!IsNonZeroAndFinite(impulse)) return false;
        return _backend->ApplyAngularImpulse(body, impulse) == internal::BodyOperationStatus::Success;
    }

    bool PhysicsSimulation::ApplyForce(const BodyHandle body, const math::Vector3& force, const f32 durationSeconds)
    {
        if (!IsValidTimedVector(force, durationSeconds)) return false;
        return _backend->ApplyForce(body, force, durationSeconds, std::nullopt) == internal::BodyOperationStatus::Success;
    }

    bool PhysicsSimulation::ApplyForce(const BodyHandle body, const math::Vector3& force, const math::Vector3& worldPoint, const f32 durationSeconds)
    {
        if (!IsValidTimedVector(force, durationSeconds) || !IsFinite(worldPoint)) return false;
        return _backend->ApplyForce(body, force, durationSeconds, worldPoint) == internal::BodyOperationStatus::Success;
    }

    bool PhysicsSimulation::ApplyTorque(const BodyHandle body, const math::Vector3& torque, const f32 durationSeconds)
    {
        if (!IsValidTimedVector(torque, durationSeconds)) return false;
        return _backend->ApplyTorque(body, torque, durationSeconds) == internal::BodyOperationStatus::Success;
    }

    bool PhysicsSimulation::ResetBodyMotion(const BodyHandle body)
    {
        return _backend->ResetBodyMotion(body) == internal::BodyOperationStatus::Success;
    }
}
