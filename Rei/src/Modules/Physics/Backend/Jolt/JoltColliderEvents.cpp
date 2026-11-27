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

    namespace
    {
        ColliderEvent ToEvent(const ColliderPair& pair, const bool entered, const ColliderEventKind kind)
        {
            return {{pair.first.Body}, {pair.second.Body}, entered, kind, pair.first.Shape, pair.second.Shape};
        }
    }

    void JoltPhysicsBackend::RemovePairs(std::set<ColliderPair>& pairs, const BodyHandle body, const ColliderEventKind kind)
    {
        std::erase_if(pairs, [&](const ColliderPair& pair)
        {
            if (pair.first.Body != body.BodyId && pair.second.Body != body.BodyId) return false;
            _colliderEvents.push_back(ToEvent(pair, false, kind));
            return true;
        });
    }

    void JoltPhysicsBackend::RemoveMissingShapePairs(const BodyHandle body, const CompoundShape* shape)
    {
        const auto missing = [&](const ContactShape& part)
        {
            if (part.Body != body.BodyId || part.Shape == 0) return false;
            return !shape || std::ranges::none_of(shape->Children, [&](const CompoundChild& child) { return child.Id == part.Shape; });
        };
        std::erase_if(_collisionPairs, [&](const ColliderPair& pair)
        {
            if (!missing(pair.first) && !missing(pair.second)) return false;
            _colliderEvents.push_back(ToEvent(pair, false, ColliderEventKind::Collision));
            return true;
        });
    }

    void JoltPhysicsBackend::UpdatePairs(std::set<ColliderPair>& previous, std::set<ColliderPair>& current, const ColliderEventKind kind)
    {
        for (const auto& pair : previous)
        {
            if (!current.contains(pair)) _colliderEvents.push_back(ToEvent(pair, false, kind));
        }
        for (const auto& pair : current)
        {
            if (!previous.contains(pair)) _colliderEvents.push_back(ToEvent(pair, true, kind));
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
            if (current.contains({first, second}) || _triggers.contains(first.Body) || _triggers.contains(second.Body)) continue;
            const auto a = _bodies.at(first.Body).Id;
            const auto b = _bodies.at(second.Body).Id;
            if (!_layerPairs.ShouldCollide(bodies.GetObjectLayer(a), bodies.GetObjectLayer(b))) continue;
            if (bodies.IsActive(a) || bodies.IsActive(b)) continue;

            // Sleeping bodies stop reporting contacts. Check geometry only if a pose or shape was edited.
            if (_movedBodies.contains(first.Body) || _movedBodies.contains(second.Body))
            {
                JPH::AllHitCollisionCollector<JPH::CollideShapeCollector> hits;
                CollectOverlaps(a, hits, _world.GetPhysicsSettings().mSpeculativeContactDistance);
                const auto firstShape = bodies.GetShape(a);
                const auto secondShape = bodies.GetShape(b);
                if (!std::ranges::any_of(hits.mHits, [&](const auto& hit)
                {
                    return hit.mBodyID2 == b &&
                        firstShape->GetSubShapeUserData(hit.mSubShapeID1) == first.Shape &&
                        secondShape->GetSubShapeUserData(hit.mSubShapeID2) == second.Shape;
                })) continue;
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
                if (other != 0) current.emplace(ContactShape{(std::min)(handle, other)}, ContactShape{(std::max)(handle, other)});
            }
        }
        UpdatePairs(_triggerPairs, current, ColliderEventKind::Trigger);
    }
}
