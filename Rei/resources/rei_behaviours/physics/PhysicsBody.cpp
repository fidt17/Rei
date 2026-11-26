#include "pch.h"
#include "PhysicsBody.h"

#include "Modules/Components/ActiveTag.h"
#include "Modules/Physics/PhysicsService.h"

namespace rei::physics
{
    bool PhysicsBody::ApplyImpulse(const math::Vector3& impulse) const
    {
        if (!IsEnabled() || _motion != BodyMotion::Dynamic) return false;

        const auto world = GetInternalWorld();
        if (!world) return false;
        ECS_WORLD(world);
        const auto entity = GetEntity();
        if (!IS_ALIVE(entity) || !HAS(entity, ActiveTag)) return false;

        auto& physics = GetPhysics();
        const auto handle = physics.GetSyncContext().GetDynamicHandle(entity);
        if (handle == BodyHandle{}) return false;

        return physics.ApplyImpulse(handle, impulse);
    }
}
