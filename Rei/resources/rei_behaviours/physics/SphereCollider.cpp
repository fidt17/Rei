#include "pch.h"
#include "SphereCollider.h"

#include <algorithm>
#include <cmath>

#include "Modules/Components/ActiveTag.h"
#include "Modules/Render/Modules/Gizmos.h"
#include "rei_behaviours/transformation/Transform.h"

namespace rei::physics
{
    bool SphereCollider::SetBounds(const math::Vector3& center, const f32 radius)
    {
        if (!std::isfinite(radius) || radius <= 0 || !std::isfinite(center.x) ||
            !std::isfinite(center.y) || !std::isfinite(center.z)) return false;
        if (_radius == radius && glm::vec3(_center) == glm::vec3(center)) return false;
        _radius = radius;
        _center = center;
        MarkChanged();
        return true;
    }

    BodyShape SphereCollider::GetBodyShape(const math::Vector3& scale) const
    {
        const auto largest = (std::max)({std::abs(scale.x), std::abs(scale.y), std::abs(scale.z)});
        return SphereShape{_radius * largest, _center * scale};
    }

    void SphereCollider::OnGizmosSelected()
    {
        ECS_WORLD(GetInternalWorld());
        const bool active = HAS(GetEntity(), ActiveTag) && IsEnabled();
        const auto& transform = GetTransform();
        const auto shape = std::get<SphereShape>(GetBodyShape(transform.GetWorldScale()));
        if (!std::isfinite(shape.Radius) || shape.Radius <= 0) return;
        const auto center = transform.GetWorldPosition() + shape.Center.Rotate(transform.GetWorldRotation());
        GetGizmos().DrawWireSphere(center, shape.Radius, render::Color(0.32f, 0.94f, 0.46f, active ? 0.9f : 0.4f));
    }
}
