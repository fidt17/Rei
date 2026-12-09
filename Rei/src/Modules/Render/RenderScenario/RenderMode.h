#pragma once

enum RenderMode
{
    Shaded = 0,
    WireframeLines = 1,
    WireframePoints = 2,

    Depth = 3,
    Grayscale = 4,
    Inversion = 5,

    BVH = 6,
    SpotLightDepth = 7,
    SpotLightShadowMask = 8,
    DirectionalShadowCascades = 9,
    LightingOnly = 10,
    CameraDepth = 11,
    CameraNormals = 12
};

constexpr bool UsesSceneAntiAliasing(const RenderMode mode)
{
    return mode == Shaded || mode == LightingOnly;
}
