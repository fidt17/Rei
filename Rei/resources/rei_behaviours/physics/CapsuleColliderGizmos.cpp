#include "pch.h"
#include "CapsuleCollider.h"

#include <cmath>

#include "Modules/Components/ActiveTag.h"
#include "Modules/Editor/TransformationControls/TransformationControl.h"
#include "Modules/Render/Modules/Overlay/Gizmos.h"
#include "rei_behaviours/transformation/Transform.h"

namespace rei::physics
{
    void CapsuleCollider::OnGizmosSelected()
    {
        ECS_WORLD(GetInternalWorld());
        const auto& transform = GetTransform();
        const auto shape = std::get<CapsuleShape>(GetBodyShape(transform.GetWorldScale()));
        if (!std::isfinite(shape.Radius + shape.CylinderHalfHeight) || shape.Radius <= 0) return;

        const auto rotation = transform.GetWorldRotation();
        const auto center = shape.Center.Rotate(rotation) + transform.GetWorldPosition();
        const auto up = math::Vector3::Up().Rotate(rotation);
        const auto top = center + up * shape.CylinderHalfHeight;
        const auto bottom = center - up * shape.CylinderHalfHeight;
        const auto controls = FILTER(editor::TransformationControl)->First();
        bool editing = false;
        if (!IS_DEAD(controls))
        {
            const auto& tool = GET(controls, editor::TransformationControl);
            editing = tool.Mode == editor::EditCapsuleCollider && tool.PrimaryTargetEntity == GetEntity() && tool.TargetEntities.size() == 1;
        }
        const bool active = HAS(GetEntity(), ActiveTag) && IsEnabled();
        const auto color = editing ? render::Color(0.56f, 1.0f, 0.29f, 1.0f)
            : render::Color(0.32f, 0.94f, 0.46f, active ? 0.9f : 0.4f);

        constexpr i32 SEGMENTS = 24;
        std::vector<glm::vec3> lines;
        lines.reserve(8 * SEGMENTS + 8);
        for (const auto& axis : {math::Vector3::Right(), math::Vector3::Forward()})
        {
            const auto radial = axis.Rotate(rotation) * shape.Radius;
            for (i32 i = 0; i < SEGMENTS; ++i)
            {
                const auto a = glm::pi<f32>() * static_cast<f32>(i) / SEGMENTS;
                const auto b = glm::pi<f32>() * static_cast<f32>(i + 1) / SEGMENTS;
                const auto start = radial * std::cos(a) + up * (shape.Radius * std::sin(a));
                const auto end = radial * std::cos(b) + up * (shape.Radius * std::sin(b));
                lines.insert(lines.end(), {top + start, top + end, bottom - start, bottom - end});
            }
            if (shape.CylinderHalfHeight > 0)
                lines.insert(lines.end(), {top + radial, bottom + radial, top - radial, bottom - radial});
        }
        auto& gizmos = GetGizmos();
        gizmos.DrawSelectionLines(lines, color);
        gizmos.DrawCircle(top, up, math::Vector3::Forward().Rotate(rotation), shape.Radius, color);
        if (shape.CylinderHalfHeight > 0)
            gizmos.DrawCircle(bottom, up, math::Vector3::Forward().Rotate(rotation), shape.Radius, color);
    }
}
