#include "pch.h"
#include "../JoltPhysicsBackendImpl.h"

#include "../JoltConversions.h"
#include "JoltQueryLayerFilter.h"
#include "JoltQueryShapeFilter.h"

#include <Jolt/Physics/Body/BodyLock.h>
#include <Jolt/Physics/Collision/CollisionCollectorImpl.h>
#include <Jolt/Physics/Collision/Shape/BoxShape.h>
#include <Jolt/Physics/Collision/Shape/CapsuleShape.h>
#include <Jolt/Physics/Collision/Shape/SphereShape.h>
#include <Jolt/Physics/Collision/ShapeCast.h>

namespace rei::physics::internal
{
    namespace
    {
        void SweepShape(const JPH::NarrowPhaseQuery& query, const math::Ray& ray, const JPH::Shape& shape, const glm::quat& rotation,
            const f32 maxDistance, const std::optional<u32> layerMask, const JPH::ObjectLayer compoundLayer,
            const JPH::EBackFaceMode convexBackFaces,
            JPH::CastShapeCollector& collector)
        {
            const QueryLayerFilter filter(layerMask, compoundLayer, CollisionLayerConfiguration::IGNORE_RAYCAST_LAYER);
            const JoltQueryShapeFilter shapes(filter);
            const auto origin = ToJoltPosition(ray.Origin);
            const auto transform = JPH::RMat44::sRotationTranslation(ToJoltRotation(rotation), origin);
            const JPH::RShapeCast cast(&shape, JPH::Vec3::sReplicate(1.0f), transform, ToJoltVector(ray.Direction) * maxDistance);
            JPH::ShapeCastSettings settings;
            settings.mUseShrunkenShapeAndConvexRadius = true;
            settings.mReturnDeepestPoint = true;
            settings.mBackFaceModeConvex = convexBackFaces;
            query.CastShape(cast, settings, origin, collector, {}, filter, {}, shapes);
        }

        std::optional<BodyCastHit> ResolveShapeHit(const JPH::BodyLockInterface& locks, const JPH::RVec3& origin,
            const f32 maxDistance, const JPH::ShapeCastResult& hit)
        {
            const JPH::BodyLockRead lock(locks, hit.mBodyID2);
            if (!lock.SucceededAndIsInBroadPhase()) return std::nullopt;
            const auto& native = lock.GetBody();
            const BodyHandle body{native.GetUserData()};
            if (body.BodyId == 0) return std::nullopt;

            return BodyCastHit{
                .Hit = {
                    .Body = body,
                    .Position = FromJoltPosition(origin + JPH::RVec3(hit.mContactPointOn2)),
                    .Distance = hit.mFraction * maxDistance,
                    .Normal = FromJoltVector((-hit.mPenetrationAxis).NormalizedOr(JPH::Vec3::sZero()))
                },
                .ShapeId = native.GetShape()->GetSubShapeUserData(hit.mSubShapeID2)
            };
        }
    }

    std::optional<BodyCastHit> JoltPhysicsBackend::SphereCast(const math::Ray& ray, const f32 radius, const f32 maxDistance,
        const std::optional<u32> layerMask) const
    {
        return CastShape(ray, JPH::SphereShape(radius), {1, 0, 0, 0}, maxDistance, layerMask);
    }

    std::optional<BodyCastHit> JoltPhysicsBackend::CapsuleCast(const math::Ray& ray, const f32 radius, const f32 cylinderHalfHeight,
        const glm::quat& rotation, const f32 maxDistance, const std::optional<u32> layerMask) const
    {
        return CastShape(ray, JPH::CapsuleShape(cylinderHalfHeight, radius), rotation, maxDistance, layerMask);
    }

    std::optional<BodyCastHit> JoltPhysicsBackend::BoxCast(const math::Ray& ray, const math::Vector3& halfExtents,
        const glm::quat& rotation, const f32 maxDistance, const std::optional<u32> layerMask) const
    {
        return CastShape(ray, JPH::BoxShape(ToJoltVector(halfExtents), 0.0f), rotation, maxDistance, layerMask);
    }

    std::vector<BodyCastHit> JoltPhysicsBackend::SphereCastAll(const math::Ray& ray, const f32 radius, const f32 maxDistance,
        const std::optional<u32> layerMask) const
    {
        return CastShapeAll(ray, JPH::SphereShape(radius), {1, 0, 0, 0}, maxDistance, layerMask);
    }

    std::vector<BodyCastHit> JoltPhysicsBackend::CapsuleCastAll(const math::Ray& ray, const f32 radius, const f32 cylinderHalfHeight,
        const glm::quat& rotation, const f32 maxDistance, const std::optional<u32> layerMask) const
    {
        return CastShapeAll(ray, JPH::CapsuleShape(cylinderHalfHeight, radius), rotation, maxDistance, layerMask);
    }

    std::vector<BodyCastHit> JoltPhysicsBackend::BoxCastAll(const math::Ray& ray, const math::Vector3& halfExtents,
        const glm::quat& rotation, const f32 maxDistance, const std::optional<u32> layerMask) const
    {
        return CastShapeAll(ray, JPH::BoxShape(ToJoltVector(halfExtents), 0.0f), rotation, maxDistance, layerMask);
    }

    std::optional<BodyCastHit> JoltPhysicsBackend::CastShape(const math::Ray& ray, const JPH::Shape& shape, const glm::quat& rotation,
        const f32 maxDistance, const std::optional<u32> layerMask) const
    {
        JPH::ClosestHitCollisionCollector<JPH::CastShapeCollector> collector;
        SweepShape(_world.GetNarrowPhaseQuery(), ray, shape, rotation, maxDistance, layerMask,
            static_cast<JPH::ObjectLayer>(_objectLayerCount), JPH::EBackFaceMode::IgnoreBackFaces, collector);
        if (!collector.HadHit()) return std::nullopt;

        return ResolveShapeHit(_world.GetBodyLockInterface(), ToJoltPosition(ray.Origin), maxDistance, collector.mHit);
    }

    std::vector<BodyCastHit> JoltPhysicsBackend::CastShapeAll(const math::Ray& ray, const JPH::Shape& shape,
        const glm::quat& rotation, const f32 maxDistance, const std::optional<u32> layerMask) const
    {
        JPH::AllHitCollisionCollector<JPH::CastShapeCollector> collector;
        // Include convex overlaps at the origin even when the sweep moves out of the target.
        SweepShape(_world.GetNarrowPhaseQuery(), ray, shape, rotation, maxDistance, layerMask,
            static_cast<JPH::ObjectLayer>(_objectLayerCount), JPH::EBackFaceMode::CollideWithBackFaces, collector);
        collector.Sort();

        std::vector<BodyCastHit> result;
        result.reserve(collector.mHits.size());
        const auto origin = ToJoltPosition(ray.Origin);
        const auto& locks = _world.GetBodyLockInterface();
        for (const auto& hit : collector.mHits)
        {
            if (const auto resolved = ResolveShapeHit(locks, origin, maxDistance, hit)) result.push_back(*resolved);
        }
        return result;
    }
}
