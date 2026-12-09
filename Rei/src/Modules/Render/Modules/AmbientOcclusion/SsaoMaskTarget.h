#pragma once

#include "Common/Primitives.h"

namespace rei::render
{
    class SsaoMaskTarget
    {
    public:
        SsaoMaskTarget() = default;
        ~SsaoMaskTarget();
        SsaoMaskTarget(const SsaoMaskTarget&) = delete;
        SsaoMaskTarget& operator=(const SsaoMaskTarget&) = delete;

        bool Bind(i32 width, i32 height);
        u32 GetTexture() const { return _texture; }
        void Dispose();

    private:
        u32 _framebuffer = 0;
        u32 _texture = 0;
        i32 _width = 0;
        i32 _height = 0;
    };
}
