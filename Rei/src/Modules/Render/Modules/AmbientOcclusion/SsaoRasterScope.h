#pragma once

#include <array>
#include "Common/Primitives.h"
#include "glad/glad.h"

namespace rei::render
{
    class SsaoRasterScope
    {
    public:
        SsaoRasterScope()
        {
            glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &_framebuffer);
            glGetIntegerv(GL_VIEWPORT, _viewport);
            glGetIntegerv(GL_ACTIVE_TEXTURE, &_activeTexture);
            for (u32 unit = 0; unit < _textures.size(); ++unit)
            {
                glActiveTexture(GL_TEXTURE0 + unit);
                glGetIntegerv(GL_TEXTURE_BINDING_2D, &_textures[unit]);
            }
            for (size_t i = 0; i < _states.size(); ++i)
            {
                _enabled[i] = glIsEnabled(_states[i]);
                if (_enabled[i]) glDisable(_states[i]);
            }
        }

        ~SsaoRasterScope()
        {
            for (size_t i = 0; i < _states.size(); ++i)
            {
                if (_enabled[i]) glEnable(_states[i]);
            }
            for (u32 unit = 0; unit < _textures.size(); ++unit)
            {
                glActiveTexture(GL_TEXTURE0 + unit);
                glBindTexture(GL_TEXTURE_2D, _textures[unit]);
            }
            glActiveTexture(_activeTexture);
            glBindFramebuffer(GL_DRAW_FRAMEBUFFER, _framebuffer);
            glViewport(_viewport[0], _viewport[1], _viewport[2], _viewport[3]);
        }

        SsaoRasterScope(const SsaoRasterScope&) = delete;
        SsaoRasterScope& operator=(const SsaoRasterScope&) = delete;

    private:
        static constexpr std::array<GLenum, 4> _states{GL_BLEND, GL_DEPTH_TEST, GL_STENCIL_TEST, GL_SCISSOR_TEST};
        std::array<GLboolean, _states.size()> _enabled{};
        std::array<i32, 3> _textures{};
        i32 _framebuffer = 0;
        i32 _viewport[4]{};
        i32 _activeTexture = GL_TEXTURE0;
    };
}
