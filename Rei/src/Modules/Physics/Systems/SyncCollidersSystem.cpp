#include "pch.h"
#include "SyncCollidersSystem.h"

#include <utility>

#include "Common/Profiling/ProfileMarkers.h"
#include "Engine/Engine.h"
#include "Engine/Services.h"
#include "Modules/Components/ActiveTag.h"
#include "Modules/Physics/PhysicsSimulation.h"
#include "rei_behaviours/physics/BoxCollider.h"
#include "rei_behaviours/physics/CapsuleCollider.h"
#include "rei_behaviours/physics/PhysicsBody.h"
#include "rei_behaviours/physics/SphereCollider.h"
#include "rei_behaviours/transformation/Transform.h"

namespace rei::physics
{
    SyncCollidersSystem::SyncCollidersSystem(const std::shared_ptr<ecs::World>& world) :
        System(world),
        _boxes(FILTER(Transform, BoxCollider, ActiveTag)),
        _spheres(FILTER(Transform, SphereCollider, ActiveTag)),
        _capsules(FILTER(Transform, CapsuleCollider, ActiveTag))
    {
    }

    const Collider* SyncCollidersSystem::FindEnabledCollider(const ecs::Entity entity) const
    {
        if (HAS(entity, BoxCollider) && GET(entity, BoxCollider).IsEnabled()) return &GET(entity, BoxCollider);
        if (HAS(entity, SphereCollider) && GET(entity, SphereCollider).IsEnabled()) return &GET(entity, SphereCollider);
        if (HAS(entity, CapsuleCollider) && GET(entity, CapsuleCollider).IsEnabled()) return &GET(entity, CapsuleCollider);
        return nullptr;
    }

    void SyncCollidersSystem::OnUpdate()
    {
        if (_boxes->Entities().empty() && _spheres->Entities().empty() && _capsules->Entities().empty() && _bodies.empty()) return;

        REI_PROFILE_SCOPE(profiling::markers::PHYSICS_SYNC_COLLIDERS.Id);
        auto& physics = internal::GetPhysicsSimulation();
        const bool isPlay = GetEngine().IsPlaymode();
        CollectColliderGroups();
        const auto retired = RetireMissingBodies(physics);
        const bool dynamicBodiesChanged = SynchronizeBodies(physics, retired.Any, isPlay);
        if (retired.Dynamic || dynamicBodiesChanged) RefreshDynamicBodies(physics);
        if (!isPlay) physics.GetSyncContext().ClearRetiredColliders();
    }

    template <typename Visitor>
    void SyncCollidersSystem::VisitEnabledColliders(const Visitor& visitor) const
    {
        for (const auto entity : _boxes->Entities())
        {
            const auto& collider = GET(entity, BoxCollider);
            if (collider.IsEnabled()) visitor(entity, collider);
        }
        for (const auto entity : _spheres->Entities())
        {
            const auto& collider = GET(entity, SphereCollider);
            if (FindEnabledCollider(entity) == &collider) visitor(entity, collider);
        }
        for (const auto entity : _capsules->Entities())
        {
            const auto& collider = GET(entity, CapsuleCollider);
            if (FindEnabledCollider(entity) == &collider) visitor(entity, collider);
        }
    }

    void SyncCollidersSystem::CollectColliderGroups()
    {
        REI_PROFILE_SCOPE(profiling::markers::PHYSICS_COLLECT_COLLIDERS.Id);
        _compoundMembers.clear();
        for (auto& [entity, group] : _compoundGroups)
        {
            group.Members.clear();
            group.GeometryDirty = false;
            group.HasTriggers = false;
        }
        _solidColliders.clear();
        _triggerColliders.clear();
        VisitEnabledColliders([&](const ecs::Entity entity, const Collider& collider)
        {
            const bool isTrigger = collider.IsTrigger();
            auto& candidates = isTrigger ? _triggerColliders : _solidColliders;
            candidates.push_back({entity, &collider});
            if (const auto entry = _bodies.find(entity); entry != _bodies.end()) entry->second.ColliderCollected = true;
            CollectCompoundMember(entity, isTrigger);
        });
        FinalizeCompoundGroups();
    }

    SyncCollidersSystem::RetiredBodies SyncCollidersSystem::RetireMissingBodies(internal::PhysicsSimulation& physics)
    {
        REI_PROFILE_SCOPE(profiling::markers::PHYSICS_RETIRE_BODIES.Id);
        RetiredBodies retired;
        for (auto entry = _bodies.begin(); entry != _bodies.end();)
        {
            auto& [entity, body] = *entry;
            const bool colliderCollected = std::exchange(body.ColliderCollected, false);
            const bool standalone = colliderCollected && !std::holds_alternative<CompoundShape>(body.Shape) &&
                !_compoundMembers.contains(entity);
            if (standalone || _compoundGroups.contains(entity))
            {
                ++entry;
                continue;
            }
            retired.Any = true;
            retired.Dynamic |= body.GetDynamicHandle() != BodyHandle{};
            if (body.Handle != BodyHandle{}) physics.RemoveBody(body.Handle, body.IsTrigger && _compoundMembers.contains(entity));
            entry = _bodies.erase(entry);
        }
        return retired;
    }

    template <typename Update>
    bool SyncCollidersSystem::SynchronizeBody(internal::PhysicsSimulation& physics, const ecs::Entity entity, const bool removed,
        const bool isPlay, const Update& update)
    {
        const auto [entry, added] = _bodies.try_emplace(entity);
        auto& body = entry->second;
        const auto previousHandle = body.GetDynamicHandle();
        const auto previousDepth = body.Depth;
        update(body, added || (removed && body.Handle == BodyHandle{}));
        SynchronizeInterpolation(physics, entity, body, isPlay);
        const auto handle = body.GetDynamicHandle();
        return previousHandle != handle || (handle != BodyHandle{} && previousDepth != body.Depth);
    }

    void SyncCollidersSystem::SynchronizeInterpolation(internal::PhysicsSimulation& physics, const ecs::Entity entity,
        const Body& body, const bool isPlay) const
    {
        // Retiring a replaced body removes its interpolation entry.
        if (body.Handle == BodyHandle{} || body.Motion == BodyMotion::Static) return;
        const bool enabled = isPlay && HAS(entity, PhysicsBody) && GET(entity, PhysicsBody).IsInterpolated();
        physics.SetBodyInterpolation(entity, body.Handle, enabled);
    }

    bool SyncCollidersSystem::SynchronizeBodies(internal::PhysicsSimulation& physics, const bool removed, const bool isPlay)
    {
        REI_PROFILE_SCOPE(profiling::markers::PHYSICS_SYNC_BODIES.Id);
        bool dynamicBodiesChanged = false;
        for (const auto& [entity, group] : _compoundGroups)
            dynamicBodiesChanged |= SynchronizeBody(physics, entity, removed, isPlay,
                [&](Body& body, bool) { SynchronizeCompound(physics, entity, group, body); });

        const auto syncCollider = [&](const ecs::Entity entity, const Collider& collider)
        {
            if (_compoundMembers.contains(entity) || _compoundGroups.contains(entity)) return;
            dynamicBodiesChanged |= SynchronizeBody(physics, entity, removed, isPlay,
                [&](Body& body, const bool changed) { SynchronizeStandalone(physics, entity, collider, body, changed); });
        };
        for (const auto& [entity, collider] : _solidColliders) syncCollider(entity, *collider);
        for (const auto& [entity, collider] : _triggerColliders) syncCollider(entity, *collider);
        _solidColliders.clear();
        _triggerColliders.clear();
        return dynamicBodiesChanged;
    }

    void SyncCollidersSystem::RefreshDynamicBodies(internal::PhysicsSimulation& physics)
    {
        auto& context = physics.GetSyncContext();
        context.ClearDynamicBodies();
        for (const auto& [entity, body] : _bodies)
        {
            const auto handle = body.GetDynamicHandle();
            if (handle != BodyHandle{}) context.AddDynamicBody(entity, handle, body.Depth);
        }
        context.SortDynamicBodies();
    }
}
