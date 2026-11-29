#include "pch.h"
#include "DispatchColliderEventsSystem.h"

#include "Common/Profiling/ProfileMarkers.h"
#include "Engine/Services.h"
#include "Modules/Components/ActiveTag.h"
#include "Modules/EntityManagement/EntityManager.h"
#include "Modules/Physics/PhysicsSimulation.h"
#include "rei_behaviours/physics/Collider.h"

namespace rei::physics
{
    void DispatchColliderEventsSystem::OnUpdate()
    {
        REI_PROFILE_SCOPE(profiling::markers::PHYSICS_DISPATCH_EVENTS.Id);
        auto& physics = internal::GetPhysicsSimulation();
        auto& context = physics.GetSyncContext();
        auto& entities = GetEntityManager();
        const auto deliver = [&](const PhysicsSyncContext::ColliderOwner receiver, const ecs::Entity other, const ColliderEvent& event)
        {
            // A collider can still receive Exit after its native shape is replaced.
            const auto entity = receiver.Entity;
            if (other == ecs::NULL_ENTITY || !IS_ALIVE(entity) ||
                !HAS(entity, ActiveTag) || !entities.HasBehaviour(entity, receiver.BehaviourId)) return;

            auto& collider = static_cast<Collider&>(entities.GetBehaviour(entity, receiver.BehaviourId));
            if (!collider.IsEnabled()) return;
            if (event.Entered && !IS_ALIVE(other)) return;
            if (event.Kind == ColliderEventKind::Trigger)
            {
                if (event.Entered) collider.TriggerEnteredEvent(other);
                else collider.TriggerExitedEvent(other);
            }
            else
            {
                if (event.Entered) collider.CollisionEnteredEvent(other);
                else collider.CollisionExitedEvent(other);
            }
        };

        for (const auto& event : physics.DrainColliderEvents())
        {
            const auto first = context.GetColliderOwner(event.First, event.FirstShape);
            const auto second = context.GetColliderOwner(event.Second, event.SecondShape);
            if (event.Entered && (first.Removed || second.Removed)) continue;
            deliver(first, second.Entity, event);
            deliver(second, first.Entity, event);
        }
        context.ClearRetiredColliders();
    }
}
