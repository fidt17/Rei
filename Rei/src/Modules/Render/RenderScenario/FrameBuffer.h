#pragma once

namespace rei::render
{
    enum class FrameBufferFormat { Srgb8, LinearHdr };
    enum class FrameBufferUsage { RenderTarget, PostProcessInput };

    class FrameBuffer
    {
    public:
        FrameBuffer(i32 width = 0, i32 height = 0, FrameBufferFormat format = FrameBufferFormat::Srgb8, FrameBufferUsage usage = FrameBufferUsage::RenderTarget);

        ~FrameBuffer();

        void EnableBuffer(i32 width, i32 height);

        u32 GetColorTexture() const;

    private:
        FrameBufferFormat _format;
        FrameBufferUsage _usage;
        u32 _fbo = 0; // frame buffer object
        u32 _colorTexture = 0;
        u32 _rbo = 0; // render buffer object for depth and stencil

        i32 _outputWidth = 1;
        i32 _outputHeight = 1;

        void CreateTextures();
        void DisposeTextures() const;
    };
}
