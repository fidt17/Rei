#include "pch.h"
#include "DirectionalLightDepthMap.h"
#include "glm/gtc/matrix_transform.hpp"

bool rei::render::DirectionalLightDepthMap::Render(const glm::vec3& direction, const glm::mat4& cameraView)
{
    constexpr f32 halfExtent = 20.0f;
    constexpr f32 halfDepth = 40.0f;
    constexpr f32 nearPlane = 0.1f;
    constexpr f32 texel = 2.0f * halfExtent / RESOLUTION;
    const auto center = glm::vec3(glm::inverse(cameraView) * glm::vec4(0, 0, -12, 1));
    const auto up = std::abs(direction.y) > 0.99f ? glm::vec3(0, 0, 1) : glm::vec3(0, 1, 0);
    const auto rotation = glm::lookAt(glm::vec3(0), direction, up);
    auto lightCenter = glm::vec3(rotation * glm::vec4(center, 1));
    lightCenter.x = std::round(lightCenter.x / texel) * texel;
    lightCenter.y = std::round(lightCenter.y / texel) * texel;
    const auto view = glm::translate(glm::mat4(1), -lightCenter - glm::vec3(0, 0, halfDepth + nearPlane)) * rotation;
    _worldToLightClip = glm::ortho(-halfExtent, halfExtent, -halfExtent, halfExtent, nearPlane, 2 * halfDepth + nearPlane) * view;
    return _depthPass.Render({&_worldToLightClip, 1});
}
