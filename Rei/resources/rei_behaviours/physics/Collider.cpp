#include "pch.h"
#include "Collider.h"

#include "Modules/EntityManagement/EntityManager.h"
#include "Modules/Physics/Components/ColliderChangedTag.h"

namespace rei::physics
{
    void Collider::SetTrigger(const bool value)
    {
        if (_isTrigger == value) return;
        _isTrigger = value;
        MarkChanged();
    }

    void Collider::Init()
    {
        MarkChanged();
    }

    void Collider::AfterREI_SET()
    {
        if (_material.Id.empty())
        {
            _material.Id = REI_DEFAULT_PHYSICS_MATERIAL_ID;
            GetEntityManager().GetBehaviourRegistry().ResolveBehaviourDependencies(GetEntity(), GetBehaviourId());
        }
        MarkChanged();
    }

    void Collider::Enable()
    {
        if (IsEnabled()) return;
        Behaviour::Enable();
        MarkChanged();
    }

    void Collider::Disable()
    {
        if (!IsEnabled()) return;
        Behaviour::Disable();
        MarkChanged();
    }

    void Collider::MarkChanged() const
    {
        const auto entity = GetEntity();
        const auto world = GetInternalWorld();
        if (entity == ecs::NULL_ENTITY || !world) return;
        ECS_WORLD(world);
        if (IS_ALIVE(entity)) GET(entity, ColliderChangedTag);
    }
}
