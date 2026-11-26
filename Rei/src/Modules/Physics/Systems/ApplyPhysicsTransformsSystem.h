#pragma once

#include "Ecs/System.h"

namespace rei::physics
{
    class ApplyPhysicsTransformsSystem final : public ecs::System
    {
    public:
        using System::System;
        void OnUpdate() override;
    };
}
