#include "pch.h"
#include "PhysicsStepSystem.h"

#include <algorithm>
#include <cmath>

#include "Common/Diagnostics/DiagnosticsService.h"
#include "Common/Time/Stopwatch.h"
#include "Engine/Services.h"
#include "Modules/Physics/PhysicsService.h"

namespace rei::physics
{
    void PhysicsStepSystem::OnUpdate()
    {
        GetDiagnostics().SetPhysicsTime(Advance(GetPhysics(), GetTime().GetDeltaSeconds()));
    }

    f32 PhysicsStepSystem::Advance(PhysicsService& physics, const f64 frameSeconds)
    {
        if (!std::isfinite(frameSeconds) || frameSeconds <= 0.0) return 0.0f;

        const auto& settings = physics.GetSettings();
        const auto stepSeconds = 1.0f / static_cast<f32>(settings.StepsPerSecond);
        f64 wholeSteps = 0.0;
        _fractionalSteps = std::modf(_fractionalSteps + frameSeconds * settings.StepsPerSecond, &wholeSteps);
        const auto steps = static_cast<u32>((std::min)(wholeSteps, static_cast<f64>(settings.MaxStepsPerFrame)));
        if (steps == 0) return 0.0f;

        time::Stopwatch stopwatch;
        stopwatch.Start();
        for (u32 step = 0; step < steps; ++step) physics.Step(stepSeconds);
        stopwatch.Stop();
        return stopwatch.ElapsedMs();
    }
}
