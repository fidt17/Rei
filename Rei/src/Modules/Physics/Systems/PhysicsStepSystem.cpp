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
    namespace
    {
        constexpr f64 STEPS_PER_SECOND = 60.0;
        constexpr f32 STEP_SECONDS = static_cast<f32>(1.0 / STEPS_PER_SECOND);
        constexpr u32 MAX_STEPS_PER_FRAME = 4;
    }

    void PhysicsStepSystem::OnUpdate()
    {
        GetDiagnostics().SetPhysicsTime(Advance(GetPhysics(), GetTime().GetDeltaSeconds()));
    }

    f32 PhysicsStepSystem::Advance(PhysicsService& physics, const f64 frameSeconds)
    {
        if (!std::isfinite(frameSeconds) || frameSeconds <= 0.0) return 0.0f;

        f64 wholeSteps = 0.0;
        _fractionalSteps = std::modf(_fractionalSteps + frameSeconds * STEPS_PER_SECOND, &wholeSteps);
        const auto steps = static_cast<u32>((std::min)(wholeSteps, static_cast<f64>(MAX_STEPS_PER_FRAME)));
        if (steps == 0) return 0.0f;

        time::Stopwatch stopwatch;
        stopwatch.Start();
        for (u32 step = 0; step < steps; ++step) physics.Step(STEP_SECONDS);
        stopwatch.Stop();
        return stopwatch.ElapsedMs();
    }
}
