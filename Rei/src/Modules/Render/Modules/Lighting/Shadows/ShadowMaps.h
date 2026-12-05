#pragma once

namespace rei::render
{
    class DirectionalLightDepthMap;
    class SpotLightDepthMap;

    struct ShadowMaps
    {
        DirectionalLightDepthMap* Directional = nullptr;
        SpotLightDepthMap* Spot = nullptr;
    };
}
