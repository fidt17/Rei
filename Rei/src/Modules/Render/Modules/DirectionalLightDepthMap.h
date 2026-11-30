#pragma once
#include "ShadowDepthPass.h"
#include "glm/vec3.hpp"

namespace rei::render
{
    class DirectionalLightDepthMap
    {
    public:
        bool Render(const glm::vec3& direction, const glm::mat4& cameraView);
        void Dispose() { _depthPass.Dispose(); }
        ShadowDepthPass& GetDepthPass() { return _depthPass; }
        const glm::mat4& GetWorldToLightClip() const { return _worldToLightClip; }

    private:
        static constexpr i32 RESOLUTION = 1024;
        ShadowDepthPass _depthPass{RESOLUTION, 1};
        glm::mat4 _worldToLightClip{1.0f};
    };
}
