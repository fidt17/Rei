#include "pch.h"
#include "JoltPhysicsBackendImpl.h"

#include "JoltConversions.h"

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
        const auto removeMissing = [&](std::set<ColliderPair>& pairs, const ColliderEventKind kind)
        {
            std::erase_if(pairs, [&](const ColliderPair& pair)
            {
                const bool firstRemoved = missing(pair.first);
                if (!firstRemoved && !missing(pair.second)) return false;

                if (kind == ColliderEventKind::Collision)
                {
                    // Replacing a static shape does not wake the body that was resting on it.
                    const auto& other = firstRemoved ? pair.second : pair.first;
                    _world.GetBodyInterface().ActivateBody(_bodies.at(other.Body).Id);
                }
                _colliderEvents.push_back(ToEvent(pair, false, kind));
                return true;
            });
        };
        removeMissing(_collisionPairs, ColliderEventKind::Collision);
        removeMissing(_triggerPairs, ColliderEventKind::Trigger);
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

    BodyOperationStatus JoltPhysicsBackend::SetTriggerAttachment(const BodyHandle trigger, const BodyHandle parent, const BodyTransform& localPose)
    {
        const auto entry = _triggers.find(trigger.BodyId);
        if (entry == _triggers.end()) return BodyOperationStatus::InvalidHandle;
        if (parent != BodyHandle{} && (!_bodies.contains(parent.BodyId) || _triggers.contains(parent.BodyId)))
            return BodyOperationStatus::InvalidHandle;

        auto& sensor = entry->second;
        sensor.Parent = parent;
        sensor.LocalPose = localPose;
        UpdateTriggerTransform(sensor);
        return BodyOperationStatus::Success;
    }

    void JoltPhysicsBackend::UpdateTriggerTransform(const Trigger& trigger)
    {
        if (trigger.Parent == BodyHandle{}) return;
        const auto parent = _bodies.find(trigger.Parent.BodyId);
        if (parent == _bodies.end()) return;

        auto& bodies = _world.GetBodyInterface();
        JPH::RVec3 position;
        JPH::Quat rotation;
        bodies.GetPositionAndRotation(parent->second.Id, position, rotation);
        bodies.SetPositionAndRotationWhenChanged(trigger.Id,
            position + JPH::RVec3(rotation * ToJoltVector(trigger.LocalPose.Position)),
            rotation * ToJoltRotation(trigger.LocalPose.Rotation), JPH::EActivation::DontActivate);
    }

    void JoltPhysicsBackend::CollectTriggerEvents()
    {
        auto& bodies = _world.GetBodyInterface();
        for (const auto& [handle, trigger] : _triggers) UpdateTriggerTransform(trigger);

        const auto getOwner = [&](const u64 handle)
        {
            const auto trigger = _triggers.find(handle);
            if (trigger == _triggers.end() || !_bodies.contains(trigger->second.Parent.BodyId)) return handle;
            return trigger->second.Parent.BodyId;
        };
        std::set<ColliderPair> current;
        for (const auto& [handle, trigger] : _triggers)
        {
            const auto owner = getOwner(handle);
            const bool stationary = bodies.GetMotionType(_bodies.at(owner).Id) == JPH::EMotionType::Static;
            JPH::AllHitCollisionCollector<JPH::CollideShapeCollector> hits;
            // A shape overlap also sees sleeping bodies, unlike contact callbacks.
            CollectOverlaps(trigger.Id, hits);
            const auto sourceShape = bodies.GetShape(trigger.Id);
            for (const auto& hit : hits.mHits)
            {
                ContactShape second{};
                JPH::EMotionType otherMotion;
                {
                    const JPH::BodyLockRead lock(_world.GetBodyLockInterface(), hit.mBodyID2);
                    if (!lock.SucceededAndIsInBroadPhase()) continue;
                    const auto& native = lock.GetBody();
                    second = {native.GetUserData(), native.GetShape()->GetSubShapeUserData(hit.mSubShapeID2)};
                    otherMotion = native.GetMotionType();
                }
                if (!_bodies.contains(second.Body)) continue;
                const auto otherOwner = getOwner(second.Body);
                if (owner == otherOwner) continue;
                if (stationary)
                {
                    if (otherOwner != second.Body) otherMotion = bodies.GetMotionType(_bodies.at(otherOwner).Id);
                    if (otherMotion == JPH::EMotionType::Static) continue;
                }

                const ContactShape first{handle, sourceShape->GetSubShapeUserData(hit.mSubShapeID1)};
                current.emplace((std::min)(first, second), (std::max)(first, second));
            }
        }
        UpdatePairs(_triggerPairs, current, ColliderEventKind::Trigger);
    }
}
