#pragma once

#include "Common/Primitives.h"
#include "glm/mat4x4.hpp"
#include <span>

namespace rei::render
{
    class SpotLightDepthMap;
    struct ShadowCaster;

    class SpotLightShadowMask
    {
    public:
        void Render(const SpotLightDepthMap& map, const glm::mat4& worldToCameraClip, std::span<const ShadowCaster> casters);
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
