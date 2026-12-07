#include "pch.h"
#include "SphereCollider.h"

#include <algorithm>
#include <cmath>

#include "Modules/Components/ActiveTag.h"
#include "Modules/Editor/TransformationControls/TransformationControl.h"
#include "Modules/Render/Modules/Overlay/Gizmos.h"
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

    ColliderShape SphereCollider::GetBodyShape(const math::Vector3& scale) const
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
        const auto rotation = transform.GetWorldRotation();
        const auto center = transform.GetWorldPosition() + shape.Center.Rotate(rotation);
        const auto controls = FILTER(editor::TransformationControl)->First();
        bool editing = false;
        if (!IS_DEAD(controls))
        {
            const auto& tool = GET(controls, editor::TransformationControl);
            editing = tool.Mode == editor::EditSphereCollider && tool.PrimaryTargetEntity == GetEntity() && tool.TargetEntities.size() == 1;
        }

        constexpr i32 SEGMENTS = 48;
        const auto color = editing ? render::Color(0.56f, 1.0f, 0.29f, 1.0f)
            : render::Color(0.32f, 0.94f, 0.46f, active ? 0.9f : 0.4f);
        const auto right = math::Vector3::Right().Rotate(rotation);
        const auto up = math::Vector3::Up().Rotate(rotation);
        const auto forward = math::Vector3::Forward().Rotate(rotation);
        auto& gizmos = GetGizmos();
        gizmos.DrawCircle(center, forward, up, shape.Radius, color, SEGMENTS, !editing);
        gizmos.DrawCircle(center, up, right, shape.Radius, color, SEGMENTS, !editing);
        gizmos.DrawCircle(center, right, forward, shape.Radius, color, SEGMENTS, !editing);
    }
}
