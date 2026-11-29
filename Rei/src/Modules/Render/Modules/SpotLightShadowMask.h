#pragma once

#include "Common/Primitives.h"
#include "glm/mat4x4.hpp"

namespace rei::render
{
    class SpotLightDepthMap;

    class SpotLightShadowMask
    {
    public:
        void Render(const SpotLightDepthMap& map, const glm::mat4& worldToCameraClip);
        void Dispose();

    private:
        bool Initialize();

        bool _initialized = false;
        u32 _program = 0;
        i32 _cameraMatrixLocation = -1;
        i32 _lightMatrixLocation = -1;
        i32 _coneSlopeLocation = -1;
        i32 _rangeLocation = -1;
    };
}
