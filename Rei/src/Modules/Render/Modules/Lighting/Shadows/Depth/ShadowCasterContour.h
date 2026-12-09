#pragma once
#include "Common/Primitives.h"
#include "glm/mat4x4.hpp"
#include "glm/vec2.hpp"
#include <array>

namespace rei::math { class Bounds; }

namespace rei::render
{
    class ShadowCasterContour
    {
    public:
        using ClipPoints = std::array<glm::vec2, 8>;

        static ShadowCasterContour FromClipPoints(ClipPoints points, f32 padding);
        bool IsEmpty() const { return _edgeCount == 0; }
        bool Intersects(const math::Bounds& localBounds, const glm::mat4& localToLightClip) const;

    private:
        struct Edge
        {
            glm::vec2 InwardNormal;
            f32 Offset;
        };

        std::array<Edge, ClipPoints{}.size()> _edges{};
        size_t _edgeCount = 0;
    };
}
