#include "pch.h"
#include "SyncBoxCollidersSystem.h"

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
#include "rei_behaviours/physics/PhysicsBody.h"
#include "rei_behaviours/transformation/Transform.h"

namespace rei::physics
{
    namespace
    {
        PhysicsMaterialProperties ReadMaterialProperties(const BoxCollider& collider)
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

    SyncBoxCollidersSystem::SyncBoxCollidersSystem(const std::shared_ptr<ecs::World>& world) :
        System(world),
        _colliders(FILTER(Transform, BoxCollider, ActiveTag))
    {
    }

    void SyncBoxCollidersSystem::OnUpdate()
    {
        if (_colliders->Entities().empty() && _bodies.empty()) return;

        REI_PROFILE_SCOPE(profiling::markers::PHYSICS_SYNC_BOXES.Id);
        auto& physics = GetPhysics();
        bool dynamicBodiesChanged = false;
        const auto removed = std::erase_if(_bodies, [&](const auto& entry)
        {
            const auto entity = entry.first;
            if (IS_ALIVE(entity) && HAS(entity, Transform) && HAS(entity, BoxCollider) && HAS(entity, ActiveTag)) return false;
            const auto& body = entry.second;
            dynamicBodiesChanged |= body.GetDynamicHandle() != BodyHandle{};
            if (body.Handle != BodyHandle{}) physics.RemoveBody(body.Handle);
            return true;
        });
        for (const auto entity : _colliders->Entities())
        {
            const auto [entry, added] = _bodies.try_emplace(entity);
            auto& body = entry->second;
            const auto previousHandle = body.GetDynamicHandle();
            const auto previousDepth = body.Depth;
            Synchronize(physics, entity, body, added || (removed != 0 && body.Handle == BodyHandle{}));
            const auto handle = body.GetDynamicHandle();
            dynamicBodiesChanged |= previousHandle != handle || (handle != BodyHandle{} && previousDepth != body.Depth);
        }
        if (dynamicBodiesChanged) RefreshDynamicBodies();
    }

    void SyncBoxCollidersSystem::RefreshDynamicBodies()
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

    void SyncBoxCollidersSystem::Synchronize(PhysicsService& physics, const ecs::Entity entity, Body& body, bool changed)
    {
        const auto& collider = GET(entity, BoxCollider);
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
        const bool motionChanged = body.Motion != motion;
        const bool isTrigger = collider.IsTrigger();
        if (!motionChanged && body.Handle != BodyHandle{} && body.IsTrigger != isTrigger &&
            physics.SetBodyTrigger(body.Handle, isTrigger))
        {
            body.IsTrigger = isTrigger;
        }
        changed = changed || motionChanged || HAS(entity, ColliderChangedTag);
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
                changed = motion == BodyMotion::Static || !GET(ancestor, TransformChangedTag).FromPhysics;
        }
        body.Depth = hierarchyLimit - remaining;

        const auto material = ReadMaterialProperties(collider);
        if (!motionChanged && body.Handle != BodyHandle{} && body.Material != material && physics.SetBodyMaterial(body.Handle, material))
        {
            body.Material = material;
        }
        if (!motionChanged && body.Handle != BodyHandle{} && mass && body.Mass != mass && physics.SetBodyMass(body.Handle, *mass))
        {
            body.Mass = mass;
        }
        if (!changed && body.Root == root) return;

        const auto& transform = GET(entity, Transform);
        const auto scale = transform.GetWorldScale();
        const auto halfExtents = collider.GetSize() * scale * 0.5f;
        const auto center = collider.GetCenter() * scale;
        const BodyTransform pose{.Position = transform.GetWorldPosition(), .Rotation = transform.GetWorldRotation()};
        body.Root = root;
        const bool shapeChanged = glm::vec3(body.HalfExtents) != glm::vec3(halfExtents) || glm::vec3(body.Center) != glm::vec3(center);
        if (!motionChanged && body.Handle != BodyHandle{} &&
            (!shapeChanged || physics.SetBoxShape(body.Handle, halfExtents, center)) &&
            physics.SetBodyTransform(body.Handle, pose))
        {
            body.HalfExtents = halfExtents;
            body.Center = center;
            return;
        }

        RemoveBody(physics, body);
        body.Handle = physics.AddBox(pose, halfExtents, center, motion, material, 0, mass, isTrigger);
        if (body.Handle != BodyHandle{} && GetEngine().IsPlaymode()) physics.GetSyncContext().RegisterCollider(body.Handle, entity);
        body.IsTrigger = isTrigger;
        body.Motion = motion;
        body.Mass = mass;
        body.HalfExtents = halfExtents;
        body.Center = center;
        body.Material = material;
    }

    void SyncBoxCollidersSystem::RemoveBody(PhysicsService& physics, Body& body)
    {
        if (body.Handle == BodyHandle{}) return;
        physics.RemoveBody(body.Handle);
        body.Handle = {};
    }
}
