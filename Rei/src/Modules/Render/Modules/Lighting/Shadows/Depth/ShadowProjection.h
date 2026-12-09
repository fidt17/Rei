#pragma once
#include "Common/Math/ClipVolume.h"
#include "ShadowCasterContour.h"
#include "glm/mat4x4.hpp"

namespace rei::render
{
    struct ShadowProjection
    {
        glm::mat4 WorldToLightClip;
        math::ClipRectangle OrthographicCasterBounds;
        ShadowCasterContour CasterContour;
    };
}
