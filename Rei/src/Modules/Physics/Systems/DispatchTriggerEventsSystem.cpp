#include "pch.h"
#include "DispatchTriggerEventsSystem.h"

#include "Engine/Services.h"
#include "Modules/Components/ActiveTag.h"
#include "Modules/Physics/PhysicsService.h"
#include "rei_behaviours/physics/BoxCollider.h"

namespace rei::physics
{
    void DispatchTriggerEventsSystem::OnUpdate()
    {
        auto& physics = GetPhysics();
        auto& context = physics.GetSyncContext();
        const auto deliver = [&](const PhysicsSyncContext::ColliderOwner receiver, const ecs::Entity other, const bool entered)
        {
            const auto entity = receiver.Entity;
            if (receiver.Removed || other == ecs::NULL_ENTITY || !IS_ALIVE(entity) ||
                !HAS(entity, BoxCollider) || !HAS(entity, ActiveTag)) return;

            Collider& collider = GET(entity, BoxCollider);
            if (!collider.IsEnabled()) return;
            if (entered && !IS_ALIVE(other)) return;
            if (entered) collider.TriggerEnteredEvent(other);
            else collider.TriggerExitedEvent(other);
        };

        for (const auto& event : physics.DrainTriggerEvents())
        {
            const auto first = context.GetColliderOwner(event.First);
            const auto second = context.GetColliderOwner(event.Second);
            if (event.Entered && (first.Removed || second.Removed)) continue;
            deliver(first, second.Entity, event.Entered);
            deliver(second, first.Entity, event.Entered);
        }
        context.ClearRetiredColliders();
    }
}
