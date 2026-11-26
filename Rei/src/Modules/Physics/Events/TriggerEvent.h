#pragma once

#include "Modules/Physics/Bodies/BodyHandle.h"

namespace rei::physics
{
    struct TriggerEvent
    {
        BodyHandle First;
        BodyHandle Second;
        bool Entered;
    };
}
