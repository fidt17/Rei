#pragma once

#include "Modules/Behaviour/Behaviour.h"
#include "Modules/Assets/Core/AssetIds.h"
#include "Modules/Assets/Core/AssetRef.h"
#include "Modules/Physics/Bodies/BodyShape.h"
#include "rei_data_assets/physics/PhysicsMaterial.h"

namespace rei::physics
{
    class Collider : public Behaviour
    {
    public:
        using Behaviour::Behaviour;

        virtual ColliderShape GetBodyShape(const math::Vector3& scale) const = 0;
        const assets::AssetRef<PhysicsMaterial>& GetMaterial() const { return _material; }
        bool IsTrigger() const { return _isTrigger; }
        i32 GetLayer() const { return _layer; }
        REI_API void SetTrigger(bool value);
        REI_API void Init() override;
        REI_API void AfterREI_SET() override;
        REI_API void Enable() override;
        REI_API void Disable() override;

        REI_EVENT(ecs::Entity) TriggerEnteredEvent;
        REI_EVENT(ecs::Entity) TriggerExitedEvent;
        REI_EVENT(ecs::Entity) CollisionEnteredEvent;
        REI_EVENT(ecs::Entity) CollisionExitedEvent;

    protected:
        SERIALIZE assets::AssetRef<PhysicsMaterial> _material = assets::AssetRef<PhysicsMaterial>(REI_DEFAULT_PHYSICS_MATERIAL_ID);
        SERIALIZE bool _isTrigger = false;
        SERIALIZE i32 _layer = 0;

        REI_API void MarkChanged() const;
    };
}
