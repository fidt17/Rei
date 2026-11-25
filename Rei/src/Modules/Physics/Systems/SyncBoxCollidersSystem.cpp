#include "pch.h"
#include "SyncBoxCollidersSystem.h"

#include "Common/Profiling/ProfileMarkers.h"
#include "Common/Transform/TransformChangedTag.h"
#include "Engine/Services.h"
#include "Modules/Components/ActiveTag.h"
#include "Modules/Physics/Components/ColliderChangedTag.h"
#include "Modules/Physics/PhysicsService.h"
#include "rei_behaviours/physics/BoxCollider.h"
#include "rei_behaviours/physics/PhysicsBody.h"
#include "rei_behaviours/transformation/Transform.h"

namespace rei::physics
{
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
        const auto removed = std::erase_if(_bodies, [&](const auto& entry)
        {
            const auto entity = entry.first;
            if (IS_ALIVE(entity) && HAS(entity, Transform) && HAS(entity, BoxCollider) && HAS(entity, ActiveTag)) return false;
            if (entry.second.Handle != BodyHandle{}) physics.RemoveBody(entry.second.Handle);
            return true;
        });
        for (const auto entity : _colliders->Entities()) Synchronize(physics, entity, removed != 0);
    }

    void SyncBoxCollidersSystem::Synchronize(PhysicsService& physics, const ecs::Entity entity, const bool colliderRemoved)
    {
        const auto [entry, added] = _bodies.try_emplace(entity);
        auto& body = entry->second;
        const auto& collider = GET(entity, BoxCollider);
        if (!collider.IsEnabled())
        {
            RemoveBody(physics, body);
            return;
        }

        auto motion = BodyMotion::Static;
        if (HAS(entity, PhysicsBody))
        {
            const auto& settings = GET(entity, PhysicsBody);
            if (settings.IsEnabled()) motion = settings.GetMotion();
        }
        const bool motionChanged = body.Motion != motion;
        bool changed = added || motionChanged || (colliderRemoved && body.Handle == BodyHandle{}) || HAS(entity, ColliderChangedTag);
        auto root = entity;
        auto remaining = _ecs->GetAllEntities().size();
        for (auto ancestor = entity; IS_ALIVE(ancestor); ancestor = GET(ancestor, Transform).GetParent())
        {
            if (remaining-- == 0 || !HAS(ancestor, Transform))
            {
                RemoveBody(physics, body);
                body.Root = ecs::NULL_ENTITY;
                return;
            }
            root = ancestor;
            changed = changed || HAS(ancestor, TransformChangedTag);
        }
        if (!changed && body.Root == root) return;

        const auto& transform = GET(entity, Transform);
        const auto halfExtents = collider.GetSize() * transform.GetWorldScale() * 0.5f;
        const BodyTransform pose{.Position = transform.GetWorldPosition(), .Rotation = transform.GetWorldRotation()};
        body.Root = root;
        if (!motionChanged && body.Handle != BodyHandle{} &&
            (glm::vec3(body.HalfExtents) == glm::vec3(halfExtents) || physics.SetBoxHalfExtents(body.Handle, halfExtents)) &&
            physics.SetBodyTransform(body.Handle, pose))
        {
            body.HalfExtents = halfExtents;
            return;
        }

        RemoveBody(physics, body);
        body.Handle = physics.AddBox(pose, halfExtents, motion);
        body.Motion = motion;
        body.HalfExtents = halfExtents;
    }

    void SyncBoxCollidersSystem::RemoveBody(PhysicsService& physics, Body& body)
    {
        if (body.Handle == BodyHandle{}) return;
        physics.RemoveBody(body.Handle);
        body.Handle = {};
    }
}
