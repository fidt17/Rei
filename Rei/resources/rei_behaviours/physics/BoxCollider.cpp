#include "pch.h"
#include "BoxCollider.h"

#include "Modules/Components/ActiveTag.h"
#include "Modules/Physics/Components/ColliderChangedTag.h"
#include "Modules/Render/Modules/Gizmos.h"
#include "rei_behaviours/transformation/Transform.h"

namespace rei::physics
{
    const math::Vector3& BoxCollider::GetSize() const
    {
        return _size;
    }

    const math::Vector3& BoxCollider::GetCenter() const
    {
        return _center;
    }

    void BoxCollider::Init()
    {
        MarkChanged();
    }

    void BoxCollider::OnGizmosSelected()
    {
        ECS_WORLD(GetInternalWorld());
        const auto active = HAS(GetEntity(), ActiveTag) && IsEnabled();
        const auto& transform = GetTransform();
        const auto scale = transform.GetWorldScale();
        const auto rotation = transform.GetWorldRotation();
        const auto center = transform.GetWorldPosition() + (GetCenter() * scale).Rotate(rotation);
        GetGizmos().DrawSelectionBox(center, GetSize() * scale, rotation,
            render::Color(0.32f, 0.94f, 0.46f, active ? 0.9f : 0.4f));
    }

    void BoxCollider::AfterREI_SET()
    {
        MarkChanged();
    }

    void BoxCollider::Enable()
    {
        if (IsEnabled()) return;
        Behaviour::Enable();
        MarkChanged();
    }

    void BoxCollider::Disable()
    {
        if (!IsEnabled()) return;
        Behaviour::Disable();
        MarkChanged();
    }

    void BoxCollider::MarkChanged() const
    {
        const auto entity = GetEntity();
        if (entity == ecs::NULL_ENTITY) return;
        const auto world = GetInternalWorld();
        if (!world) return;
        const auto registry = world->GetRegistry();
        if (registry->IsAlive(entity)) registry->Get<ColliderChangedTag>(entity);
    }
}
