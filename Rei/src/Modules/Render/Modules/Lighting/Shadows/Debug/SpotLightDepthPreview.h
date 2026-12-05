#pragma once

#include "Common/Primitives.h"

namespace rei::render
{
    class SpotLightDepthMap;

    class SpotLightDepthPreview
    {
    public:
        void Render(const SpotLightDepthMap& map);
        void Dispose();

    private:
        bool Initialize();

        bool _initialized = false;
        u32 _program = 0;
        u32 _vao = 0;
        i32 _nearClipLocation = -1;
        i32 _farClipLocation = -1;
    };
}
