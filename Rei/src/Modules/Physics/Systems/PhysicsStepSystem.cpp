#include "pch.h"
#include "PhysicsStepSystem.h"

#include <algorithm>
#include <cmath>

#include "Common/Diagnostics/DiagnosticsService.h"
#include "Common/Profiling/ProfileMarkers.h"
#include "Common/Time/Stopwatch.h"
#include "Engine/Services.h"
#include "Modules/Behaviour/Components/BehaviourCollection.h"
#include "Modules/Behaviour/Components/StartBehavioursEvent.h"
#include "Modules/Components/ActiveTag.h"
#include "Modules/EntityManagement/EntityManager.h"
#include "Modules/Physics/PhysicsSimulation.h"

namespace rei::physics
{
    PhysicsStepSystem::PhysicsStepSystem(const std::shared_ptr<ecs::World>& world) :
        System(world),
        _activeBehaviours(FILTER(BehaviourCollection, ActiveTag))
    {
    }

    void PhysicsStepSystem::OnUpdate()
    {
        GetDiagnostics().SetPhysicsTime(Advance(internal::GetPhysicsSimulation(), GetTime().GetDeltaSeconds()));
    }

    f32 PhysicsStepSystem::Advance(internal::PhysicsSimulation& physics, const f64 frameSeconds)
    {
        if (!std::isfinite(frameSeconds) || frameSeconds <= 0.0) return 0.0f;

        const auto& settings = physics.GetSettings();
        const auto stepSeconds = 1.0f / static_cast<f32>(settings.StepsPerSecond);
        f64 wholeSteps = 0.0;
        _fractionalSteps = std::modf(_fractionalSteps + frameSeconds * settings.StepsPerSecond, &wholeSteps);
        physics.SetInterpolationAlpha(static_cast<f32>(_fractionalSteps));
        const auto steps = static_cast<u32>((std::min)(wholeSteps, static_cast<f64>(settings.MaxStepsPerFrame)));
        if (steps == 0) return 0.0f;

        time::Stopwatch stopwatch;
        stopwatch.Start();
        const auto activeEntities = _activeBehaviours->Entities();
        physics.StepFixed(stepSeconds, steps, [&](const f32 seconds) { RunFixedUpdates(activeEntities, seconds); });
        stopwatch.Stop();
        return stopwatch.ElapsedMs();
    }

    void PhysicsStepSystem::RunFixedUpdates(const std::span<const ecs::Entity> activeEntities, const f32 stepSeconds)
    {
        if (activeEntities.empty()) return;

        REI_PROFILE_SCOPE(profiling::markers::FIXED_BEHAVIOURS.Id);
        auto& entities = GetEntityManager();
        for (const auto entity : activeEntities)
        {
            if (!IS_ALIVE(entity) || !HAS(entity, ActiveTag) || !HAS(entity, BehaviourCollection)) continue;
            const auto behaviours = GET(entity, BehaviourCollection).FixedUpdates;
            for (const auto id : behaviours)
            {
                if (!IS_ALIVE(entity) || !HAS(entity, ActiveTag)) break;
                if (!entities.HasBehaviour(entity, id)) continue;
                if (HAS(entity, StartBehavioursEvent))
                {
                    const auto& pending = GET(entity, StartBehavioursEvent).Behaviours;
                    if (std::ranges::find(pending, id) != pending.end()) continue;
                }

                auto& behaviour = entities.GetBehaviour(entity, id);
                if (!behaviour.IsEnabled()) continue;
                REI_PROFILE_SCOPE(profiling::markers::FIXED_BEHAVIOUR_CALLBACK.Id);
                behaviour.FixedUpdate(stepSeconds);
            }
        }
    }
}
