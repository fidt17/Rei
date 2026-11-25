#include "pch.h"
#include "BoxCollider.h"

#include "Modules/Physics/Components/ColliderChangedTag.h"

namespace rei::physics
{
    const math::Vector3& BoxCollider::GetSize() const
    {
        return _size;
    }

    void BoxCollider::Init()
    {
        MarkChanged();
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
