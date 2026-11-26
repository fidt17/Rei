#pragma once

#include "Modules/Behaviour/Behaviour.h"
#include "Modules/Physics/Components/ColliderChangedTag.h"

namespace rei::physics
{
    class Collider : public Behaviour
    {
    public:
        using Behaviour::Behaviour;

        bool IsTrigger() const { return _isTrigger; }

        void SetTrigger(const bool value)
        {
            if (_isTrigger == value) return;
            _isTrigger = value;
            MarkChanged();
        }

        REI_EVENT(ecs::Entity) TriggerEnteredEvent;
        REI_EVENT(ecs::Entity) TriggerExitedEvent;
        REI_EVENT(ecs::Entity) CollisionEnteredEvent;
        REI_EVENT(ecs::Entity) CollisionExitedEvent;

    protected:
        SERIALIZE bool _isTrigger = false;

        void MarkChanged() const
        {
            const auto entity = GetEntity();
            const auto world = GetInternalWorld();
            if (entity == ecs::NULL_ENTITY || !world) return;
            ECS_WORLD(world);
            if (IS_ALIVE(entity)) GET(entity, ColliderChangedTag);
        }
    };
}
