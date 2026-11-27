#include "pch.h"
#include "JoltPhysicsBackendImpl.h"

#include "JoltConversions.h"
#include "Modules/Physics/Layers/CollisionLayerConfiguration.h"

#include <Jolt/Physics/Body/Body.inl>
#include <Jolt/Physics/Body/BodyLock.h>
#include <Jolt/Physics/Collision/CastResult.h>
#include <Jolt/Physics/Collision/ObjectLayer.h>

namespace rei::physics::internal
{
    namespace
    {
        class RaycastLayerFilter final : public JPH::ObjectLayerFilter
        {
        public:
            explicit RaycastLayerFilter(const std::optional<u32> mask) : _mask(mask) {}

            bool ShouldCollide(const JPH::ObjectLayer layer) const override
            {
                if (!_mask) return layer != CollisionLayerConfiguration::IGNORE_RAYCAST_LAYER;
                return layer < CollisionLayerConfiguration::SLOT_COUNT && (*_mask & (u32{1} << layer)) != 0;
            }

        private:
            std::optional<u32> _mask;
        };
    }

    std::optional<RaycastHit> JoltPhysicsBackend::Raycast(const math::Ray& ray, const f32 maxDistance, const std::optional<u32> layerMask) const
    {
        const RaycastLayerFilter filter(layerMask);
        const auto joltRay = ToJoltRay(ray, maxDistance);
        JPH::RayCastResult hit;
        if (!_world.GetNarrowPhaseQuery().CastRay(joltRay, hit, {}, filter)) return std::nullopt;

        const JPH::BodyLockRead lock(_world.GetBodyLockInterface(), hit.mBodyID);
        if (!lock.SucceededAndIsInBroadPhase()) return std::nullopt;

        const auto& native = lock.GetBody();
        const BodyHandle body{native.GetUserData()};
        if (body.BodyId == 0) return std::nullopt;

        const auto position = joltRay.GetPointOnRay(hit.mFraction);
        const auto normal = hit.mFraction > 0.0f
            ? FromJoltVector(native.GetWorldSpaceSurfaceNormal(hit.mSubShapeID2, position))
            : math::Vector3{};
        return RaycastHit{
            .Body = body,
            .Position = FromJoltPosition(position),
            .Distance = hit.mFraction * maxDistance,
            .Normal = normal
        };
    }
}
