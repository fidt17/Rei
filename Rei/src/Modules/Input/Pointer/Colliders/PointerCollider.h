#pragma once
#include "ColliderType.h"
#include "Common/Math/Ray.h"

namespace rei::physics
{
    class PointerCollider
    {
    public:
        PointerCollider() = default;
        virtual ~PointerCollider() = default;

        virtual ColliderType GetType() const = 0;

        virtual bool IsAvailable() const { return true; }

        virtual bool Intersect(const math::Ray& ray, const glm::mat4& modelMatrix, math::Vector3& out_intersectionPoint) const = 0;
    };
}
