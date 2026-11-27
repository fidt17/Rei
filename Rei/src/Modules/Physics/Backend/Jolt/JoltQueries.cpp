#include "pch.h"
#include "JoltPhysicsBackendImpl.h"

#include "JoltConversions.h"
#include "JoltQueryLayerFilter.h"

#include <unordered_set>

#include <Jolt/Physics/Body/Body.inl>
#include <Jolt/Physics/Body/BodyLock.h>
#include <Jolt/Physics/Collision/CastResult.h>
#include <Jolt/Physics/Collision/CollideShape.h>
#include <Jolt/Physics/Collision/CollisionCollectorImpl.h>
#include <Jolt/Physics/Collision/Shape/BoxShape.h>
#include <Jolt/Physics/Collision/Shape/CapsuleShape.h>
#include <Jolt/Physics/Collision/Shape/SphereShape.h>

namespace rei::physics::internal
{
    namespace
    {
        std::optional<BodyCastHit> ResolveRayHit(const JPH::BodyLockInterface& locks, const JPH::RRayCast& ray,
            const f32 maxDistance, const JPH::RayCastResult& hit)
        {
            const JPH::BodyLockRead lock(locks, hit.mBodyID);
            if (!lock.SucceededAndIsInBroadPhase()) return std::nullopt;

            const auto& native = lock.GetBody();
            const BodyHandle body{native.GetUserData()};
            if (body.BodyId == 0) return std::nullopt;

            const auto position = ray.GetPointOnRay(hit.mFraction);
            const auto normal = hit.mFraction > 0.0f
                ? FromJoltVector(native.GetWorldSpaceSurfaceNormal(hit.mSubShapeID2, position))
                : math::Vector3{};
            return BodyCastHit{
                .Hit = {.Body = body, .Position = FromJoltPosition(position), .Distance = hit.mFraction * maxDistance, .Normal = normal},
                .ShapeId = native.GetShape()->GetSubShapeUserData(hit.mSubShapeID2)
            };
        }
    }

    std::optional<BodyCastHit> JoltPhysicsBackend::Raycast(const math::Ray& ray, const f32 maxDistance, const std::optional<u32> layerMask) const
    {
        const QueryLayerFilter filter(layerMask, CollisionLayerConfiguration::IGNORE_RAYCAST_LAYER);
        const auto joltRay = ToJoltRay(ray, maxDistance);
        JPH::RayCastResult hit;
        if (!_world.GetNarrowPhaseQuery().CastRay(joltRay, hit, {}, filter)) return std::nullopt;

        return ResolveRayHit(_world.GetBodyLockInterface(), joltRay, maxDistance, hit);
    }

    std::vector<BodyCastHit> JoltPhysicsBackend::RaycastAll(const math::Ray& ray, const f32 maxDistance,
        const std::optional<u32> layerMask) const
    {
        const QueryLayerFilter filter(layerMask, CollisionLayerConfiguration::IGNORE_RAYCAST_LAYER);
        const auto joltRay = ToJoltRay(ray, maxDistance);
        JPH::AllHitCollisionCollector<JPH::CastRayCollector> collector;
        _world.GetNarrowPhaseQuery().CastRay(joltRay, JPH::RayCastSettings{}, collector, {}, filter);
        collector.Sort();

        std::vector<BodyCastHit> result;
        result.reserve(collector.mHits.size());
        const auto& locks = _world.GetBodyLockInterface();
        for (const auto& hit : collector.mHits)
        {
            if (const auto resolved = ResolveRayHit(locks, joltRay, maxDistance, hit)) result.push_back(*resolved);
        }
        return result;
    }

    std::vector<BodyHandle> JoltPhysicsBackend::OverlapSphere(const math::Vector3& center, const f32 radius,
        const std::optional<u32> layerMask) const
    {
        return OverlapShape(center, JPH::SphereShape(radius), {1, 0, 0, 0}, layerMask);
    }

    std::vector<BodyHandle> JoltPhysicsBackend::OverlapCapsule(const math::Vector3& center, const f32 radius,
        const f32 cylinderHalfHeight, const glm::quat& rotation, const std::optional<u32> layerMask) const
    {
        return OverlapShape(center, JPH::CapsuleShape(cylinderHalfHeight, radius), rotation, layerMask);
    }

    std::vector<BodyHandle> JoltPhysicsBackend::OverlapBox(const math::Vector3& center, const math::Vector3& halfExtents,
        const glm::quat& rotation, const std::optional<u32> layerMask) const
    {
        return OverlapShape(center, JPH::BoxShape(ToJoltVector(halfExtents), 0.0f), rotation, layerMask);
    }

    std::vector<BodyHandle> JoltPhysicsBackend::OverlapShape(const math::Vector3& center, const JPH::Shape& shape,
        const glm::quat& rotation, const std::optional<u32> layerMask) const
    {
        const QueryLayerFilter filter(layerMask);
        const auto position = ToJoltPosition(center);
        const auto transform = JPH::RMat44::sRotationTranslation(ToJoltRotation(rotation), position);
        JPH::AllHitCollisionCollector<JPH::CollideShapeCollector> collector;
        _world.GetNarrowPhaseQuery().CollideShape(&shape, JPH::Vec3::sReplicate(1.0f), transform, {}, position, collector, {}, filter);

        std::unordered_set<u32> visited;
        std::vector<BodyHandle> bodies;
        bodies.reserve(collector.mHits.size());
        for (const auto& hit : collector.mHits)
        {
            if (!visited.insert(hit.mBodyID2.GetIndexAndSequenceNumber()).second) continue;
            const JPH::BodyLockRead lock(_world.GetBodyLockInterface(), hit.mBodyID2);
            if (!lock.SucceededAndIsInBroadPhase()) continue;
            const auto bodyId = lock.GetBody().GetUserData();
            if (bodyId != 0) bodies.push_back({bodyId});
        }
        return bodies;
    }
}
