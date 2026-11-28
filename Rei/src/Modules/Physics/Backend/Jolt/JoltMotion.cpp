#include "pch.h"
#include "JoltPhysicsBackendImpl.h"

#include "JoltConversions.h"

#include <algorithm>
#include <Jolt/Physics/Body/BodyLock.h>

namespace rei::physics::internal
{
    BodyOperationStatus JoltPhysicsBackend::SetKinematicTarget(const BodyHandle body, const BodyTransform& transform)
    {
        const auto entry = _bodies.find(body.BodyId);
        if (entry == _bodies.end()) return BodyOperationStatus::InvalidHandle;
        if (_world.GetBodyInterface().GetMotionType(entry->second.Id) != JPH::EMotionType::Kinematic)
            return BodyOperationStatus::BackendFailure;

        _kinematicTargets.insert_or_assign(body.BodyId, transform);
        return BodyOperationStatus::Success;
    }

    void JoltPhysicsBackend::PrepareKinematicMotion(const f32 stepSpan)
    {
        auto& bodies = _world.GetBodyInterface();
        for (auto it = _kinematicTargets.begin(); it != _kinematicTargets.end();)
        {
            const auto id = _bodies.at(it->first).Id;
            if (auto& target = it->second)
            {
                bodies.MoveKinematic(id, ToJoltPosition(target->Position), ToJoltRotation(target->Rotation), stepSpan);
                _movedBodies.insert(it->first);
                // Keep the entry so the next batch can stop a body with no new target.
                target.reset();
                ++it;
            }
            else
            {
                bodies.SetLinearAndAngularVelocity(id, JPH::Vec3::sZero(), JPH::Vec3::sZero());
                it = _kinematicTargets.erase(it);
            }
        }
    }

    std::optional<BodyVelocity> JoltPhysicsBackend::GetBodyVelocity(const BodyHandle body) const
    {
        const auto entry = _bodies.find(body.BodyId);
        if (entry == _bodies.end()) return std::nullopt;

        const JPH::BodyLockRead lock(_world.GetBodyLockInterface(), entry->second.Id);
        if (!lock.Succeeded() || !lock.GetBody().IsDynamic()) return std::nullopt;

        const auto& native = lock.GetBody();
        return BodyVelocity{FromJoltVector(native.GetLinearVelocity()), FromJoltVector(native.GetAngularVelocity())};
    }

    BodyOperationStatus JoltPhysicsBackend::SetBodyVelocity(const BodyHandle body, const BodyVelocity& velocity)
    {
        const auto entry = _bodies.find(body.BodyId);
        if (entry == _bodies.end()) return BodyOperationStatus::InvalidHandle;

        auto& bodies = _world.GetBodyInterface();
        const auto id = entry->second.Id;
        if (bodies.GetMotionType(id) != JPH::EMotionType::Dynamic) return BodyOperationStatus::BackendFailure;

        bodies.SetLinearAndAngularVelocity(id, ToJoltVector(velocity.Linear), ToJoltVector(velocity.Angular));
        return BodyOperationStatus::Success;
    }

    BodyOperationStatus JoltPhysicsBackend::SetBodyMotionProperties(const BodyHandle body, const BodyMotionProperties& properties)
    {
        const auto entry = _bodies.find(body.BodyId);
        if (entry == _bodies.end()) return BodyOperationStatus::InvalidHandle;

        const auto id = entry->second.Id;
        bool gravityChanged = false;
        {
            const JPH::BodyLockWrite lock(_world.GetBodyLockInterface(), id);
            if (!lock.Succeeded() || !lock.GetBody().IsDynamic()) return BodyOperationStatus::BackendFailure;

            auto& motion = *lock.GetBody().GetMotionProperties();
            gravityChanged = motion.GetGravityFactor() != properties.GravityFactor;
            motion.SetGravityFactor(properties.GravityFactor);
            motion.SetLinearDamping(properties.LinearDamping);
            motion.SetAngularDamping(properties.AngularDamping);
        }
        if (gravityChanged) _world.GetBodyInterface().ActivateBody(id);
        return BodyOperationStatus::Success;
    }

    BodyOperationStatus JoltPhysicsBackend::ApplyImpulse(const BodyHandle body, const math::Vector3& impulse,
        const std::optional<math::Vector3>& worldPoint)
    {
        const auto entry = _bodies.find(body.BodyId);
        if (entry == _bodies.end()) return BodyOperationStatus::InvalidHandle;

        auto& bodies = _world.GetBodyInterface();
        const auto id = entry->second.Id;
        if (bodies.GetMotionType(id) != JPH::EMotionType::Dynamic) return BodyOperationStatus::BackendFailure;

        const auto nativeImpulse = ToJoltVector(impulse);
        if (worldPoint) bodies.AddImpulse(id, nativeImpulse, ToJoltPosition(*worldPoint));
        else bodies.AddImpulse(id, nativeImpulse);
        return BodyOperationStatus::Success;
    }

    BodyOperationStatus JoltPhysicsBackend::ApplyAngularImpulse(const BodyHandle body, const math::Vector3& impulse)
    {
        const auto entry = _bodies.find(body.BodyId);
        if (entry == _bodies.end()) return BodyOperationStatus::InvalidHandle;

        auto& bodies = _world.GetBodyInterface();
        const auto id = entry->second.Id;
        if (bodies.GetMotionType(id) != JPH::EMotionType::Dynamic) return BodyOperationStatus::BackendFailure;

        bodies.AddAngularImpulse(id, ToJoltVector(impulse));
        return BodyOperationStatus::Success;
    }

    BodyOperationStatus JoltPhysicsBackend::ApplyForce(const BodyHandle body, const math::Vector3& force, const f32 durationSeconds,
        const std::optional<math::Vector3>& worldPoint)
    {
        const auto entry = _bodies.find(body.BodyId);
        if (entry == _bodies.end()) return BodyOperationStatus::InvalidHandle;

        const auto id = entry->second.Id;
        const JPH::BodyLockRead lock(_world.GetBodyLockInterface(), id);
        if (!lock.Succeeded() || !lock.GetBody().IsDynamic()) return BodyOperationStatus::BackendFailure;

        std::optional<JPH::RVec3> localPoint;
        if (worldPoint)
        {
            const auto inverse = lock.GetBody().GetWorldTransform().InversedRotationTranslation();
            localPoint = inverse * ToJoltPosition(*worldPoint);
        }
        _forces.push_back({id, ToJoltVector(force), durationSeconds, localPoint});
        return BodyOperationStatus::Success;
    }

    BodyOperationStatus JoltPhysicsBackend::ApplyTorque(const BodyHandle body, const math::Vector3& torque, const f32 durationSeconds)
    {
        const auto entry = _bodies.find(body.BodyId);
        if (entry == _bodies.end()) return BodyOperationStatus::InvalidHandle;

        const auto id = entry->second.Id;
        if (_world.GetBodyInterface().GetMotionType(id) != JPH::EMotionType::Dynamic) return BodyOperationStatus::BackendFailure;

        _torques.push_back({id, ToJoltVector(torque), durationSeconds});
        return BodyOperationStatus::Success;
    }

    BodyOperationStatus JoltPhysicsBackend::ResetBodyMotion(const BodyHandle body)
    {
        const auto entry = _bodies.find(body.BodyId);
        if (entry == _bodies.end()) return BodyOperationStatus::InvalidHandle;

        const JPH::BodyLockWrite lock(_world.GetBodyLockInterface(), entry->second.Id);
        if (!lock.Succeeded() || !lock.GetBody().IsDynamic()) return BodyOperationStatus::BackendFailure;

        lock.GetBody().GetMotionProperties()->ResetMotion();
        RemoveScheduledLoads(entry->second.Id);
        return BodyOperationStatus::Success;
    }

    f32 JoltPhysicsBackend::ConsumeStepFraction(f64& remainingSeconds, const f32 deltaSeconds)
    {
        const auto activeSeconds = (std::min)(remainingSeconds, static_cast<f64>(deltaSeconds));
        remainingSeconds -= activeSeconds;
        return static_cast<f32>(activeSeconds / deltaSeconds);
    }

    void JoltPhysicsBackend::RemoveScheduledLoads(const JPH::BodyID id)
    {
        std::erase_if(_forces, [id](const ScheduledForce& force) { return force.Body == id; });
        std::erase_if(_torques, [id](const ScheduledTorque& torque) { return torque.Body == id; });
    }

    void JoltPhysicsBackend::ApplyScheduledLoads(const f32 deltaSeconds)
    {
        auto& bodies = _world.GetBodyInterface();
        for (auto& force : _forces)
        {
            const auto value = force.Force * ConsumeStepFraction(force.RemainingSeconds, deltaSeconds);
            if (force.LocalPoint)
            {
                const auto point = bodies.GetWorldTransform(force.Body) * *force.LocalPoint;
                bodies.AddForce(force.Body, value, point, JPH::EActivation::Activate);
            }
            else bodies.AddForce(force.Body, value, JPH::EActivation::Activate);
        }
        std::erase_if(_forces, [](const ScheduledForce& force) { return force.RemainingSeconds <= 0.0; });

        for (auto& torque : _torques)
        {
            const auto value = torque.Torque * ConsumeStepFraction(torque.RemainingSeconds, deltaSeconds);
            bodies.AddTorque(torque.Body, value, JPH::EActivation::Activate);
        }
        std::erase_if(_torques, [](const ScheduledTorque& torque) { return torque.RemainingSeconds <= 0.0; });
    }
}
