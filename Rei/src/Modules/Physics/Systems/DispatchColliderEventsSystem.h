#pragma once

#include "Ecs/System.h"

namespace rei::physics
{
    class DispatchColliderEventsSystem final : public ecs::System
    {
    public:
        using System::System;
        void OnUpdate() override;
    };
}
