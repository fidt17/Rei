#include "pch.h"
#include "SsaoMaskTarget.h"

#include "glad/glad.h"

namespace rei::render
{
    SsaoMaskTarget::~SsaoMaskTarget() { Dispose(); }

    bool SsaoMaskTarget::Bind(const i32 width, const i32 height)
    {
        if (_framebuffer == 0 || width != _width || height != _height)
        {
            Dispose();
            glGenFramebuffers(1, &_framebuffer);
            glBindFramebuffer(GL_DRAW_FRAMEBUFFER, _framebuffer);
            glGenTextures(1, &_texture);
            glBindTexture(GL_TEXTURE_2D, _texture);
            glTexImage2D(GL_TEXTURE_2D, 0, GL_R8, width, height, 0, GL_RED, GL_UNSIGNED_BYTE, nullptr);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
            glFramebufferTexture2D(GL_DRAW_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, _texture, 0);
            if (glCheckFramebufferStatus(GL_DRAW_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE)
            {
                LOG_ERROR("SSAO framebuffer is incomplete")
                Dispose();
                return false;
            }
            _width = width;
            _height = height;
        }
        else
        {
            glBindFramebuffer(GL_DRAW_FRAMEBUFFER, _framebuffer);
        }
        glViewport(0, 0, width, height);
        return true;
    }

    void SsaoMaskTarget::Dispose()
    {
        if (_framebuffer == 0) return;
        glDeleteFramebuffers(1, &_framebuffer);
        glDeleteTextures(1, &_texture);
        _framebuffer = _texture = 0;
        _width = _height = 0;
    }
}
