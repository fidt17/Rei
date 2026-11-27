#include "pch.h"
#include "SyncCollidersSystem.h"

#include <algorithm>
#include <cmath>

#include "Common/Profiling/ProfileMarkers.h"
#include "Common/Transform/TransformChangedTag.h"
#include "Engine/Engine.h"
#include "Engine/Services.h"
#include "Modules/Components/ActiveTag.h"
#include "Modules/Physics/Components/ColliderChangedTag.h"
#include "Modules/Physics/PhysicsService.h"
#include "rei_behaviours/physics/BoxCollider.h"
#include "rei_behaviours/physics/CapsuleCollider.h"
#include "rei_behaviours/physics/PhysicsBody.h"
#include "rei_behaviours/physics/SphereCollider.h"
#include "rei_behaviours/transformation/Transform.h"

namespace rei::physics
{
    namespace
    {
        PhysicsMaterialProperties ReadMaterialProperties(const Collider& collider)
        {
            PhysicsMaterialProperties material;
            const auto* asset = collider.GetMaterial().Get();
            if (asset == nullptr) return material;

            const auto friction = asset->GetFriction();
            const auto bounciness = asset->GetBounciness();
            if (std::isfinite(friction)) material.Friction = (std::max)(0.0f, friction);
            if (std::isfinite(bounciness)) material.Bounciness = std::clamp(bounciness, 0.0f, 1.0f);
            return material;
        }
    }

    SyncCollidersSystem::SyncCollidersSystem(const std::shared_ptr<ecs::World>& world) :
        System(world),
        _boxes(FILTER(Transform, BoxCollider, ActiveTag)),
        _spheres(FILTER(Transform, SphereCollider, ActiveTag)),
        _capsules(FILTER(Transform, CapsuleCollider, ActiveTag))
    {
    }

    void SyncCollidersSystem::OnUpdate()
    {
        if (_boxes->Entities().empty() && _spheres->Entities().empty() && _capsules->Entities().empty() && _bodies.empty()) return;

        REI_PROFILE_SCOPE(profiling::markers::PHYSICS_SYNC_COLLIDERS.Id);
        auto& physics = GetPhysics();
        bool dynamicBodiesChanged = false;
        const auto removed = std::erase_if(_bodies, [&](const auto& entry)
        {
            const auto entity = entry.first;
            if (IS_ALIVE(entity) && HAS(entity, Transform) && HAS(entity, ActiveTag) &&
                (HAS(entity, BoxCollider) || HAS(entity, SphereCollider) || HAS(entity, CapsuleCollider))) return false;
            const auto& body = entry.second;
            dynamicBodiesChanged |= body.GetDynamicHandle() != BodyHandle{};
            if (body.Handle != BodyHandle{}) physics.RemoveBody(body.Handle);
            return true;
        });
        const auto sync = [&](const ecs::Entity entity, const Collider& collider)
        {
            const auto [entry, added] = _bodies.try_emplace(entity);
            auto& body = entry->second;
            const auto previousHandle = body.GetDynamicHandle();
            const auto previousDepth = body.Depth;
            Synchronize(physics, entity, collider, body, added || (removed != 0 && body.Handle == BodyHandle{}));
            const auto handle = body.GetDynamicHandle();
            dynamicBodiesChanged |= previousHandle != handle || (handle != BodyHandle{} && previousDepth != body.Depth);
        };
        // One shape per entity. Keep box, sphere, capsule priority when several are enabled.
        for (const auto entity : _boxes->Entities())
        {
            const auto& box = GET(entity, BoxCollider);
            if (box.IsEnabled() || (!HAS(entity, SphereCollider) && !HAS(entity, CapsuleCollider))) sync(entity, box);
        }
        for (const auto entity : _spheres->Entities())
        {
            if (HAS(entity, BoxCollider) && GET(entity, BoxCollider).IsEnabled()) continue;
            const auto& sphere = GET(entity, SphereCollider);
            if (sphere.IsEnabled() || !HAS(entity, CapsuleCollider)) sync(entity, sphere);
        }
        for (const auto entity : _capsules->Entities())
        {
            if ((HAS(entity, BoxCollider) && GET(entity, BoxCollider).IsEnabled()) ||
                (HAS(entity, SphereCollider) && GET(entity, SphereCollider).IsEnabled())) continue;
            sync(entity, GET(entity, CapsuleCollider));
        }
        if (dynamicBodiesChanged) RefreshDynamicBodies();
        if (!GetEngine().IsPlaymode()) physics.GetSyncContext().ClearRetiredColliders();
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

    void SyncCollidersSystem::Synchronize(PhysicsService& physics, const ecs::Entity entity, const Collider& collider, Body& body, bool changed)
    {
        if (!collider.IsEnabled())
        {
            RemoveBody(physics, body);
            return;
        }

        auto motion = BodyMotion::Static;
        std::optional<f32> mass;
        if (HAS(entity, PhysicsBody))
        {
            const auto& settings = GET(entity, PhysicsBody);
            if (settings.IsEnabled())
            {
                motion = settings.GetMotion();
                if (motion == BodyMotion::Dynamic) mass = settings.GetMass();
            }
        }
        const bool replaceBody = body.Motion != motion || body.ColliderId != collider.GetBehaviourId();
        const bool isTrigger = collider.IsTrigger();
        const auto layer = physics.ResolveCollisionLayer(collider.GetLayer());
        if (!replaceBody && body.Handle != BodyHandle{} && body.Layer != layer && physics.SetBodyLayer(body.Handle, layer))
            body.Layer = layer;
        if (!replaceBody && body.Handle != BodyHandle{} && body.IsTrigger != isTrigger &&
            physics.SetBodyTrigger(body.Handle, isTrigger))
        {
            body.IsTrigger = isTrigger;
        }
        changed = changed || replaceBody || HAS(entity, ColliderChangedTag);
        auto root = entity;
        const auto hierarchyLimit = _ecs->GetAllEntities().size();
        auto remaining = hierarchyLimit;
        for (auto ancestor = entity; IS_ALIVE(ancestor); ancestor = GET(ancestor, Transform).GetParent())
        {
            if (remaining-- == 0 || !HAS(ancestor, Transform))
            {
                RemoveBody(physics, body);
                body.Root = ecs::NULL_ENTITY;
                return;
            }
            root = ancestor;
            if (!changed && HAS(ancestor, TransformChangedTag))
                changed = motion != BodyMotion::Dynamic || !GET(ancestor, TransformChangedTag).FromPhysics;
        }
        body.Depth = hierarchyLimit - remaining;

        const auto material = ReadMaterialProperties(collider);
        if (!replaceBody && body.Handle != BodyHandle{} && body.Material != material && physics.SetBodyMaterial(body.Handle, material))
        {
            body.Material = material;
        }
        if (!replaceBody && body.Handle != BodyHandle{} && mass && body.Mass != mass && physics.SetBodyMass(body.Handle, *mass))
        {
            body.Mass = mass;
        }
        if (!changed && body.Root == root) return;

        const auto& transform = GET(entity, Transform);
        const auto shape = collider.GetBodyShape(transform.GetWorldScale());
        const BodyTransform pose{.Position = transform.GetWorldPosition(), .Rotation = transform.GetWorldRotation()};
        body.Root = root;
        if (!replaceBody && body.Handle != BodyHandle{} &&
            (body.Shape == shape || physics.SetBodyShape(body.Handle, shape)))
        {
            const bool driveKinematic = motion == BodyMotion::Kinematic && GetEngine().IsPlaymode();
            const bool updated = driveKinematic ? physics.SetKinematicTarget(body.Handle, pose) : physics.SetBodyTransform(body.Handle, pose);
            if (updated)
            {
                body.Shape = shape;
                return;
            }
        }

        RemoveBody(physics, body);
        body.Handle = physics.AddBody(pose, shape, motion, material, layer, mass, isTrigger);
        body.ColliderId = collider.GetBehaviourId();
        if (body.Handle != BodyHandle{})
            physics.GetSyncContext().RegisterCollider(body.Handle, entity, body.ColliderId);
        body.IsTrigger = isTrigger;
        body.Layer = layer;
        body.Motion = motion;
        body.Mass = mass;
        body.Shape = shape;
        body.Material = material;
    }

    void SyncCollidersSystem::RemoveBody(PhysicsService& physics, Body& body)
    {
        if (body.Handle == BodyHandle{}) return;
        physics.RemoveBody(body.Handle);
        body.Handle = {};
    }
}
