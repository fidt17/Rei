#pragma once

#include "Engine/Services.h"
#include "Modules/Assets/Core/AssetIds.h"
#include "Modules/Assets/Core/AssetManager.h"
#include "Modules/Physics/PhysicsService.h"
#include "rei_data_assets/physics/CollisionLayers.h"

namespace rei::physics
{
    inline void LoadPhysicsSettings()
    {
        const auto config = GetAssetManager().GetById<PhysicsProjectSettings>(REI_PHYSICS_SETTINGS_ID);
        if (config.IsLoaded() && !GetPhysics().Configure(config->GetSettings(), config->GetRules()))
            LOG_WARNING("Invalid project physics settings. Using defaults.")
    }
}
