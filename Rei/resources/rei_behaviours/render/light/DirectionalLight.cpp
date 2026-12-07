#include "pch.h"
#include "DirectionalLight.h"
#include "Modules/Components/ActiveTag.h"
#include "Modules/Render/Modules/Lighting/LightGizmoGeometry.h"
#include "Modules/Render/Modules/Overlay/Gizmos.h"
#include "Modules/Render/Modules/Lighting/LightUtility.h"

void rei::render::DirectionalLight::OnGizmosSelected()
{
    ECS_WORLD(GetInternalWorld());
    const auto active = HAS(GetEntity(), ActiveTag) && IsEnabled();
    const auto& transform = GetTransform();
    const auto shape = light_gizmo_geometry::Directional(transform.GetWorldPosition(), light_utility::WorldRotation(transform));
    const auto color = Color(1, 0.82f, 0.15f, active ? 0.85f : 0.4f);
    GetGizmos().DrawSelectionLines(shape.Outer, color);
    GetGizmos().DrawSelectionLines(shape.Inner, color);
}

f32 rei::render::DirectionalLight::GetStrength() const
{
    return std::isfinite(_strength) && _strength > 0 ? _strength : 0;
}

rei::math::Vector3 rei::render::DirectionalLight::GetWorldDirection() const
{
    return light_utility::WorldRotation(GetTransform()) * glm::vec3(0, 0, 1);
}
