#include "pch.h"
#include "JoltPhysicsBackendImpl.h"

#include <algorithm>
#include <utility>

#include <Jolt/Physics/Body/BodyFilter.h>
#include <Jolt/Physics/Collision/CollideShape.h>
#include <Jolt/Physics/Collision/CollisionCollectorImpl.h>

namespace rei::physics::internal
{
    std::vector<ColliderEvent> JoltPhysicsBackend::DrainColliderEvents()
    {
        return std::exchange(_colliderEvents, {});
    }

    void JoltPhysicsBackend::RemovePairs(std::set<ColliderPair>& pairs, const BodyHandle body, const ColliderEventKind kind)
    {
        std::erase_if(pairs, [&](const ColliderPair& pair)
        {
            if (pair.first != body.BodyId && pair.second != body.BodyId) return false;
            _colliderEvents.push_back({{pair.first}, {pair.second}, false, kind});
            return true;
        });
    }

    void JoltPhysicsBackend::UpdatePairs(std::set<ColliderPair>& previous, std::set<ColliderPair>& current, const ColliderEventKind kind)
    {
        for (const auto& [first, second] : previous)
        {
            if (!current.contains({first, second})) _colliderEvents.push_back({{first}, {second}, false, kind});
        }
        for (const auto& [first, second] : current)
        {
            if (!previous.contains({first, second})) _colliderEvents.push_back({{first}, {second}, true, kind});
        }
        previous.swap(current);
    }

    void JoltPhysicsBackend::CollectOverlaps(const JPH::BodyID id, JPH::CollideShapeCollector& hits, const f32 separation) const
    {
        const auto& bodies = _world.GetBodyInterface();
        const auto layer = bodies.GetObjectLayer(id);
        JPH::CollideShapeSettings settings;
        settings.mMaxSeparationDistance = separation;
        _world.GetNarrowPhaseQuery().CollideShape(bodies.GetShape(id).GetPtr(), JPH::Vec3::sReplicate(1.0f),
            bodies.GetCenterOfMassTransform(id), settings, JPH::RVec3::sZero(), hits,
            _world.GetDefaultBroadPhaseLayerFilter(layer), _world.GetDefaultLayerFilter(layer),
            JPH::IgnoreSingleBodyFilter(id));
    }

    void JoltPhysicsBackend::RetainSleepingCollisions(std::set<ColliderPair>& current) const
    {
        const auto& bodies = _world.GetBodyInterface();
        for (const auto& [first, second] : _collisionPairs)
        {
            if (current.contains({first, second}) || _triggers.contains(first) || _triggers.contains(second)) continue;
            const auto a = _bodies.at(first).Id;
            const auto b = _bodies.at(second).Id;
            if (!_layerPairs.ShouldCollide(bodies.GetObjectLayer(a), bodies.GetObjectLayer(b))) continue;
            if (bodies.IsActive(a) || bodies.IsActive(b)) continue;

            // Sleeping bodies stop reporting contacts. Check geometry only if a pose or shape was edited.
            if (_movedBodies.contains(first) || _movedBodies.contains(second))
            {
                JPH::AllHitCollisionCollector<JPH::CollideShapeCollector> hits;
                CollectOverlaps(a, hits, _world.GetPhysicsSettings().mSpeculativeContactDistance);
                if (!std::ranges::any_of(hits.mHits, [b](const auto& hit) { return hit.mBodyID2 == b; })) continue;
            }
            current.emplace(first, second);
        }
    }

    void JoltPhysicsBackend::CollectTriggerEvents()
    {
        auto& bodies = _world.GetBodyInterface();
        std::set<ColliderPair> current;
        for (const auto& [handle, id] : _triggers)
        {
            const bool stationary = bodies.GetMotionType(id) == JPH::EMotionType::Static;
            JPH::AllHitCollisionCollector<JPH::CollideShapeCollector> hits;
            // A shape overlap also sees sleeping bodies, unlike contact callbacks.
            CollectOverlaps(id, hits);
            for (const auto& hit : hits.mHits)
            {
                if (stationary && bodies.GetMotionType(hit.mBodyID2) == JPH::EMotionType::Static) continue;
                const auto other = bodies.GetUserData(hit.mBodyID2);
                if (other != 0) current.emplace((std::min)(handle, other), (std::max)(handle, other));
            }
        }
        UpdatePairs(_triggerPairs, current, ColliderEventKind::Trigger);
    }
}
