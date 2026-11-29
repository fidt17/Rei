#pragma once

#include "Engine/Services.h"
#include "Modules/Assets/Core/AssetIds.h"
#include "Modules/Assets/Core/AssetManager.h"
#include "rei_data_assets/physics/CollisionLayers.h"

namespace rei::physics
{
    namespace internal
    {
        REI_API void ApplyProjectPhysicsSettings(const PhysicsProjectSettings& config);
    }

    inline void LoadPhysicsSettings()
    {
        const auto config = GetAssetManager().GetById<PhysicsProjectSettings>(REI_PHYSICS_SETTINGS_ID);
        if (config.IsLoaded()) internal::ApplyProjectPhysicsSettings(*config.Get());
    }
}
