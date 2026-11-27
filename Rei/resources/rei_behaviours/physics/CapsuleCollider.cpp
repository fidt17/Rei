#include "pch.h"
#include "CapsuleCollider.h"

#include <algorithm>
#include <cmath>

namespace rei::physics
{
    bool CapsuleCollider::SetBounds(const math::Vector3& center, const f32 radius, const f32 height)
    {
        if (!std::isfinite(radius) || radius <= 0 || !std::isfinite(height) || height * 0.5f < radius ||
            !std::isfinite(center.x) || !std::isfinite(center.y) || !std::isfinite(center.z)) return false;
        if (_radius == radius && _height == height && glm::vec3(_center) == glm::vec3(center)) return false;
        _radius = radius;
        _height = height;
        _center = center;
        MarkChanged();
        return true;
    }

    void CapsuleCollider::AfterREI_SET()
    {
        if (!std::isfinite(_radius * 2) || _radius <= 0) _radius = 0.5f;
        if (!std::isfinite(_height)) _height = 2.0f;
        _height = (std::max)(_height, _radius * 2);
        Collider::AfterREI_SET();
    }

    ColliderShape CapsuleCollider::GetBodyShape(const math::Vector3& scale) const
    {
        const auto radialScale = (std::max)(std::abs(scale.x), std::abs(scale.z));
        return CapsuleShape{_radius * radialScale, (_height * 0.5f - _radius) * std::abs(scale.y), _center * scale};
    }
}
