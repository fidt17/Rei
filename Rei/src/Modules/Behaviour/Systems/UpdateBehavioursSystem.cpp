#include "pch.h"
#include "Common/Profiling/ProfileMarkers.h"
#include "UpdateBehavioursSystem.h"

#include "Modules/Behaviour/Components/BehaviourCollection.h"
#include "Modules/Components/ActiveTag.h"
#include "Modules/EntityManagement/EntityManager.h"

namespace rei::behaviour
{
    UpdateBehavioursSystem::UpdateBehavioursSystem(const std::shared_ptr<ecs::World>& world, const std::shared_ptr<EntityManager>& entityManager) :
        System(world),
        _entityManager(entityManager)
    {
        _f = FILTER(BehaviourCollection, ActiveTag);
    }

    void UpdateBehavioursSystem::OnUpdate()
    {
        REI_PROFILE_SCOPE(profiling::markers::BEHAVIOURS.Id);
        FOR(e, _f)
        {
            if (!IS_ALIVE(e) || !HAS(e, BehaviourCollection)) continue;
            const auto behaviours = GET(e, BehaviourCollection).Updates;
            for (const auto behaviourId : behaviours)
            {
                if (!IS_ALIVE(e)) break;
                if (!_entityManager->HasBehaviour(e, behaviourId)) continue;
                auto& behaviour = _entityManager->GetBehaviour(e, behaviourId);
                if (!behaviour.IsEnabled()) continue;
                REI_PROFILE_SCOPE(profiling::markers::BEHAVIOUR_CALLBACK.Id);
                behaviour.Update();
            }
        }
    }
}
