#include "pch.h"
#include "SyncCollidersSystem.h"

#include <algorithm>

#include "Common/Profiling/ProfileMarkers.h"
#include "Engine/Engine.h"
#include "Engine/Services.h"
#include "Modules/Components/ActiveTag.h"
#include "Modules/Physics/PhysicsService.h"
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
        auto& physics = GetPhysics();
        const bool isPlay = GetEngine().IsPlaymode();
        auto& interpolation = physics.GetSyncContext().GetPoseInterpolation();
        const auto visitColliders = [&](const auto& visitor)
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
        };
        _compoundMembers.clear();
        for (auto& [entity, group] : _compoundGroups)
        {
            group.Members.clear();
            group.GeometryDirty = false;
            group.HasTriggers = false;
        }
        _triggerEntities.clear();
        visitColliders([&](const ecs::Entity entity, const Collider& collider)
        {
            const bool isTrigger = collider.IsTrigger();
            if (isTrigger) _triggerEntities.push_back(entity);
            CollectCompoundMember(entity, isTrigger);
        });
        FinalizeCompoundGroups();
        bool dynamicBodiesChanged = false;
        const auto removed = std::erase_if(_bodies, [&](const auto& entry)
        {
            const auto entity = entry.first;
            if (_compoundGroups.contains(entity)) return false;
            if (!std::holds_alternative<CompoundShape>(entry.second.Shape) && !_compoundMembers.contains(entity) &&
                IS_ALIVE(entity) && HAS(entity, Transform) && HAS(entity, ActiveTag) &&
                FindEnabledCollider(entity)) return false;
            const auto& body = entry.second;
            dynamicBodiesChanged |= body.GetDynamicHandle() != BodyHandle{};
            if (body.Handle != BodyHandle{}) physics.RemoveBody(body.Handle, body.IsTrigger && _compoundMembers.contains(entity));
            return true;
        });
        const auto sync = [&](const ecs::Entity entity, const auto& update)
        {
            const auto [entry, added] = _bodies.try_emplace(entity);
            auto& body = entry->second;
            const auto previousHandle = body.GetDynamicHandle();
            const auto previousDepth = body.Depth;
            update(body, added || (removed != 0 && body.Handle == BodyHandle{}));
            if (isPlay && body.Handle != BodyHandle{} && body.Motion != BodyMotion::Static &&
                HAS(entity, PhysicsBody) && GET(entity, PhysicsBody).IsInterpolated())
            {
                if (!interpolation.Tracks(entity, body.Handle))
                    if (const auto pose = physics.GetBodyTransform(body.Handle)) interpolation.Track(entity, body.Handle, *pose);
            }
            else if (!interpolation.Empty()) interpolation.Untrack(entity);
            const auto handle = body.GetDynamicHandle();
            dynamicBodiesChanged |= previousHandle != handle || (handle != BodyHandle{} && previousDepth != body.Depth);
        };
        const auto syncCollider = [&](const ecs::Entity entity, const Collider& collider)
        {
            if (_compoundMembers.contains(entity) || _compoundGroups.contains(entity)) return;
            sync(entity, [&](Body& body, const bool added) { Synchronize(physics, entity, collider, body, added); });
        };
        for (const auto& [entity, group] : _compoundGroups)
            sync(entity, [&](Body& body, bool) { SynchronizeCompound(physics, entity, group, body); });
        visitColliders([&](const ecs::Entity entity, const Collider& collider)
        {
            if (!collider.IsTrigger()) syncCollider(entity, collider);
        });
        for (const auto entity : _triggerEntities) syncCollider(entity, *FindEnabledCollider(entity));
        if (dynamicBodiesChanged) RefreshDynamicBodies();
        if (!isPlay) physics.GetSyncContext().ClearRetiredColliders();
    }

    void SyncCollidersSystem::RefreshDynamicBodies()
    {
        auto& context = GetPhysics().GetSyncContext();
        context.ClearDynamicBodies();
        for (const auto& [entity, body] : _bodies)
        {
            const auto handle = body.GetDynamicHandle();
            if (handle != BodyHandle{}) context.AddDynamicBody(entity, handle, body.Depth);
        }
        context.SortDynamicBodies();
    }
}
