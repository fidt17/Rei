#include "pch.h"
#include "../JoltPhysicsBackendImpl.h"

#include "../JoltConversions.h"

#include <Jolt/Physics/Body/BodyLock.h>
#include <Jolt/Physics/Collision/CollideShape.h>
#include <Jolt/Physics/Collision/CollisionCollectorImpl.h>

namespace rei::physics::internal
{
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
            const auto sourceLayer = bodies.GetObjectLayer(trigger.Id);
            for (const auto& hit : hits.mHits)
            {
                ContactShape second{};
                JPH::EMotionType otherMotion;
                JPH::ObjectLayer otherLayer;
                {
                    const JPH::BodyLockRead lock(_world.GetBodyLockInterface(), hit.mBodyID2);
                    if (!lock.SucceededAndIsInBroadPhase()) continue;
                    const auto& native = lock.GetBody();
                    second = {native.GetUserData(), native.GetShape()->GetSubShapeUserData(hit.mSubShapeID2)};
                    otherMotion = native.GetMotionType();
                    otherLayer = JoltColliderMaterial::ResolveLayer(*native.GetShape(), hit.mSubShapeID2, native.GetObjectLayer());
                }
                if (!_bodies.contains(second.Body) ||
                    !_layerPairs.ShouldCollide(JoltColliderMaterial::ResolveLayer(*sourceShape, hit.mSubShapeID1, sourceLayer), otherLayer)) continue;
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
