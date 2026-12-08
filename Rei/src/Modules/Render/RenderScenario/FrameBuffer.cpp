#include "FrameBuffer.h"

#include "glad/glad.h"

rei::render::FrameBuffer::FrameBuffer(const i32 width, const i32 height, const FrameBufferFormat format, const FrameBufferUsage usage)
    :
    _format(format),
    _usage(usage),
    _outputWidth(width),
    _outputHeight(height)
{
    glGenFramebuffers(1, &_fbo);
    glBindFramebuffer(GL_FRAMEBUFFER, _fbo);

    CreateTextures();
}

rei::render::FrameBuffer::~FrameBuffer()
{
    DisposeMultisample();
    glDeleteFramebuffers(1, &_fbo);
    DisposeTextures();
}

void rei::render::FrameBuffer::EnableBuffer(const i32 width, const i32 height, const i32 samples)
{
    const bool resized = _outputWidth != width || _outputHeight != height;
    if (resized)
    {
        _outputWidth = width;
        _outputHeight = height;
        glBindFramebuffer(GL_FRAMEBUFFER, _fbo);
        CreateTextures();
    }

    if (resized || samples != _requestedSamples)
    {
        DisposeMultisample();
        _requestedSamples = samples;
        if (samples > 1 && width > 0 && height > 0 && _usage == FrameBufferUsage::RenderTarget)
            AllocateMultisample(samples);
    }

    glBindFramebuffer(GL_FRAMEBUFFER, _multisampleFbo ? _multisampleFbo : _fbo);
    if (_samples > 0) glEnable(GL_MULTISAMPLE);

    if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE)
    {
        LOG_ERROR("FrameBuffer setup is not complete")
    }
}

void rei::render::FrameBuffer::ResolveColor() const
{
    if (_samples == 0) return;
    glBindFramebuffer(GL_READ_FRAMEBUFFER, _multisampleFbo);
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, _fbo);
    glBlitFramebuffer(0, 0, _outputWidth, _outputHeight, 0, 0, _outputWidth, _outputHeight, GL_COLOR_BUFFER_BIT, GL_NEAREST);
}

u32 rei::render::FrameBuffer::GetColorTexture() const
{
    return _colorTexture;
}

void rei::render::FrameBuffer::CreateTextures()
{
    if (_outputWidth == 0 || _outputHeight == 0) return;

    DisposeTextures();

    // Configure color texture
    glGenTextures(1, &_colorTexture);
    glBindTexture(GL_TEXTURE_2D, _colorTexture);

    const bool hdr = _format == FrameBufferFormat::LinearHdr;
    glTexImage2D(GL_TEXTURE_2D, 0, hdr ? GL_RGBA16F : GL_SRGB8_ALPHA8, _outputWidth, _outputHeight, 0, GL_RGBA, hdr ? GL_FLOAT : GL_UNSIGNED_BYTE, nullptr);
    const auto filter = _usage == FrameBufferUsage::PostProcessInput ? GL_LINEAR : GL_NEAREST;
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, filter);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, filter);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, _colorTexture, 0);
    glBindTexture(GL_TEXTURE_2D, 0);

    if (_usage == FrameBufferUsage::PostProcessInput) return;

    // Configure depth-stencil render buffer
    glGenRenderbuffers(1, &_rbo);
    glBindRenderbuffer(GL_RENDERBUFFER, _rbo);
    glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH24_STENCIL8, _outputWidth, _outputHeight);
    glBindRenderbuffer(GL_RENDERBUFFER, 0);
    glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_STENCIL_ATTACHMENT, GL_RENDERBUFFER, _rbo);
}

void rei::render::FrameBuffer::DisposeTextures() const
{
    glDeleteTextures(1, &_colorTexture);
    glDeleteRenderbuffers(1, &_rbo);
}

void rei::render::FrameBuffer::AllocateMultisample(const i32 requestedSamples)
{
    i32 availableSamples = 0;
    glGetIntegerv(GL_MAX_SAMPLES, &availableSamples);
    for (i32 samples = requestedSamples; samples > 1; samples /= 2)
    {
        if (samples > availableSamples) continue;
        if (CreateMultisample(samples))
        {
            _samples = samples;
            break;
        }
        DisposeMultisample();
    }
    if (_samples != requestedSamples) LOG("Framebuffer MSAA requested {}x, using {} samples", requestedSamples, _samples)
}

bool rei::render::FrameBuffer::CreateMultisample(const i32 samples)
{
    glGenFramebuffers(1, &_multisampleFbo);
    glBindFramebuffer(GL_FRAMEBUFFER, _multisampleFbo);
    const auto attach = [&](const GLenum attachment, const GLenum format, u32& renderbuffer)
    {
        glGenRenderbuffers(1, &renderbuffer);
        glBindRenderbuffer(GL_RENDERBUFFER, renderbuffer);
        glRenderbufferStorageMultisample(GL_RENDERBUFFER, samples, format, _outputWidth, _outputHeight);
        i32 actualSamples = 0;
        glGetRenderbufferParameteriv(GL_RENDERBUFFER, GL_RENDERBUFFER_SAMPLES, &actualSamples);
        glFramebufferRenderbuffer(GL_FRAMEBUFFER, attachment, GL_RENDERBUFFER, renderbuffer);
        return actualSamples == samples;
    };
    const auto format = _format == FrameBufferFormat::LinearHdr ? GL_RGBA16F : GL_SRGB8_ALPHA8;
    const bool color = attach(GL_COLOR_ATTACHMENT0, format, _multisampleColor);
    const bool depthStencil = attach(GL_DEPTH_STENCIL_ATTACHMENT, GL_DEPTH24_STENCIL8, _multisampleDepthStencil);
    glBindRenderbuffer(GL_RENDERBUFFER, 0);
    return color && depthStencil && glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE;
}

void rei::render::FrameBuffer::DisposeMultisample()
{
    if (_multisampleFbo == 0) return;
    glDeleteFramebuffers(1, &_multisampleFbo);
    glDeleteRenderbuffers(1, &_multisampleColor);
    glDeleteRenderbuffers(1, &_multisampleDepthStencil);
    _multisampleFbo = 0;
    _multisampleColor = 0;
    _multisampleDepthStencil = 0;
    _samples = 0;
}
