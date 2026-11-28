#pragma once

#include <optional>

#include "glm/mat4x4.hpp"

namespace rei
{
    class Transform;

    namespace render
    {
        std::optional<glm::mat4> GetRenderOffset(const Transform& transform);
        glm::mat4 GetRenderModelMatrix(const Transform& transform);
    }
}
