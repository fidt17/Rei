#include "pch.h"
#include "LoadPhysicsSettings.h"

#include "PhysicsSimulation.h"

namespace rei::physics::internal
{
    void ApplyProjectPhysicsSettings(const PhysicsProjectSettings& config)
    {
        if (!GetPhysicsSimulation().Configure(config.GetSettings(), config.GetRules()))
            LOG_WARNING("Invalid project physics settings. Using defaults.")
    }
}
