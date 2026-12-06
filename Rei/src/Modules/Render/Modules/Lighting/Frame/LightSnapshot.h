#pragma once
#include <vector>

#include "Common/Math/Vector3.h"
#include "Ecs/Entity.h"
#include "Modules/Render/Color/Color.h"
#include "rei_data_assets/render/RendererSettings.h"

namespace rei::render
{
    struct LightSnapshot
    {
        struct AmbientLightData
        {
            Color LinearColor{0, 0, 0, 1};
            f32 Strength = 0;
        };

        struct DirectionalLightData
        {
            math::Vector3 WorldDirection{0, 0, 1};
            math::Vector3 ViewDirection{0, 0, 1};
            Color LinearColor{0, 0, 0, 1};
            f32 Strength = 0;
            bool CastShadows = false;
        };

        struct PointLightData
        {
            ecs::Entity Entity = ecs::NULL_ENTITY;
            math::Vector3 Position{};
            f32 Strength = 0;
            f32 Range = 0;
            Color LinearColor{0, 0, 0, 1};
        };

        struct SpotLightData : PointLightData
        {
            math::Vector3 Direction{0, 0, 1};
            math::Vector3 Up{0, 1, 0};
            f32 InnerCosine = 1;
            f32 OuterCosine = 1;
            f32 OuterAngle = 0;
            bool CastShadows = false;
        };

        struct LightingSettings
        {
            i32 PointLightLimit = 0;
            i32 SpotLightLimit = 0;
            RendererSettings::DirectionalShadows DirectionalShadows;
            RendererSettings::SpotShadows SpotShadows;
        };

        LightingSettings Settings;
        AmbientLightData Ambient;
        DirectionalLightData Directional;
        std::vector<PointLightData> PointLights;
        std::vector<SpotLightData> SpotLights;
        u64 PointSelectionRevision = 0;
        u64 SpotSelectionRevision = 0;
    };
}
