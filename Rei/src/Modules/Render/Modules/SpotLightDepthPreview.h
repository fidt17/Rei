#pragma once

#include "Common/Primitives.h"

namespace rei::render
{
    class SpotLightDepthPreview
    {
    public:
        void Render();
        void Dispose();

    private:
        bool Initialize();

        bool _initialized = false;
        u32 _framebuffer = 0;
        u32 _depthTexture = 0;
        u32 _depthProgram = 0;
        u32 _previewProgram = 0;
        u32 _previewVao = 0;
        i32 _modelToLightClipLocation = -1;
        i32 _nearClipLocation = -1;
        i32 _farClipLocation = -1;
    };
}
