#pragma once

#include "Common/Primitives.h"
#include "Ecs/System.h"

namespace rei::physics
{
    class PhysicsService;

    class PhysicsStepSystem final : public ecs::System
    {
    public:
        using System::System;

        void OnUpdate() override;
        f32 Advance(PhysicsService& physics, f64 frameSeconds);

    private:
        f64 _fractionalSteps = 0.0;
    };
}
