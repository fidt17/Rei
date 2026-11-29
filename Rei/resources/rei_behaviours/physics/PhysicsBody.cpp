#include "pch.h"
#include "PhysicsBody.h"

#include "Modules/Components/ActiveTag.h"
#include "Modules/Physics/PhysicsSimulation.h"

namespace rei::physics
{
    std::optional<BodyVelocity> PhysicsBody::GetVelocity() const
    {
        const auto handle = GetDynamicHandle();
        if (handle == BodyHandle{}) return std::nullopt;
        return internal::GetPhysicsSimulation().GetBodyVelocity(handle);
    }

    bool PhysicsBody::SetVelocity(const BodyVelocity& velocity) const
    {
        const auto handle = GetDynamicHandle();
        return handle != BodyHandle{} && internal::GetPhysicsSimulation().SetBodyVelocity(handle, velocity);
    }

    bool PhysicsBody::ApplyImpulse(const math::Vector3& impulse) const
    {
        const auto handle = GetDynamicHandle();
        return handle != BodyHandle{} && internal::GetPhysicsSimulation().ApplyImpulse(handle, impulse);
    }

    bool PhysicsBody::ApplyImpulse(const math::Vector3& impulse, const math::Vector3& worldPoint) const
    {
        const auto handle = GetDynamicHandle();
        return handle != BodyHandle{} && internal::GetPhysicsSimulation().ApplyImpulse(handle, impulse, worldPoint);
    }

    bool PhysicsBody::ApplyAngularImpulse(const math::Vector3& impulse) const
    {
        const auto handle = GetDynamicHandle();
        return handle != BodyHandle{} && internal::GetPhysicsSimulation().ApplyAngularImpulse(handle, impulse);
    }

    bool PhysicsBody::ApplyForce(const math::Vector3& force, const f32 durationSeconds) const
    {
        const auto handle = GetDynamicHandle();
        return handle != BodyHandle{} && internal::GetPhysicsSimulation().ApplyForce(handle, force, durationSeconds);
    }

    bool PhysicsBody::ApplyForce(const math::Vector3& force, const math::Vector3& worldPoint, const f32 durationSeconds) const
    {
        const auto handle = GetDynamicHandle();
        return handle != BodyHandle{} && internal::GetPhysicsSimulation().ApplyForce(handle, force, worldPoint, durationSeconds);
    }

    bool PhysicsBody::ApplyTorque(const math::Vector3& torque, const f32 durationSeconds) const
    {
        const auto handle = GetDynamicHandle();
        return handle != BodyHandle{} && internal::GetPhysicsSimulation().ApplyTorque(handle, torque, durationSeconds);
    }

    bool PhysicsBody::ResetMotion() const
    {
        const auto handle = GetDynamicHandle();
        return handle != BodyHandle{} && internal::GetPhysicsSimulation().ResetBodyMotion(handle);
    }

    BodyHandle PhysicsBody::GetDynamicHandle() const
    {
        if (!IsEnabled() || GetMotion() != BodyMotion::Dynamic) return {};

        const auto world = GetInternalWorld();
        if (!world) return {};
        ECS_WORLD(world);
        const auto entity = GetEntity();
        if (!IS_ALIVE(entity) || !HAS(entity, ActiveTag)) return {};

        return internal::GetPhysicsSimulation().GetDynamicBodyHandle(entity);
    }
}
