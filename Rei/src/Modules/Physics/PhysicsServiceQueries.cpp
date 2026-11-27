#include "pch.h"
#include "PhysicsService.h"
#include "PhysicsValidation.h"

#include <cmath>

#include "Backend/IPhysicsBackend.h"

namespace rei::physics
{
    std::optional<RaycastHit> PhysicsService::Raycast(const math::Ray& ray, const f32 maxDistance) const
    {
        return CastWithMask(ray, maxDistance, std::nullopt);
    }

    std::optional<RaycastHit> PhysicsService::Raycast(const math::Ray& ray, const f32 maxDistance,
        const std::initializer_list<std::string_view> layerNames) const
    {
        return CastWithMask(ray, maxDistance, _collisionLayers.BuildMask(layerNames));
    }

    std::vector<RaycastHit> PhysicsService::RaycastAll(const math::Ray& ray, const f32 maxDistance) const
    {
        return RaycastAllWithMask(ray, maxDistance, std::nullopt);
    }

    std::vector<RaycastHit> PhysicsService::RaycastAll(const math::Ray& ray, const f32 maxDistance,
        const std::initializer_list<std::string_view> layerNames) const
    {
        return RaycastAllWithMask(ray, maxDistance, _collisionLayers.BuildMask(layerNames));
    }

    std::optional<CastHit> PhysicsService::SphereCast(const math::Ray& ray, const f32 radius, const f32 maxDistance) const
    {
        return CastWithMask(ray, maxDistance, std::nullopt, radius);
    }

    std::optional<CastHit> PhysicsService::SphereCast(const math::Ray& ray, const f32 radius, const f32 maxDistance,
        const std::initializer_list<std::string_view> layerNames) const
    {
        return CastWithMask(ray, maxDistance, _collisionLayers.BuildMask(layerNames), radius);
    }

    std::optional<CastHit> PhysicsService::CapsuleCast(const math::Ray& ray, const f32 radius, const f32 height,
        const glm::quat& rotation, const f32 maxDistance) const
    {
        return CapsuleCastWithMask(ray, radius, height, rotation, maxDistance, std::nullopt);
    }

    std::optional<CastHit> PhysicsService::CapsuleCast(const math::Ray& ray, const f32 radius, const f32 height,
        const glm::quat& rotation, const f32 maxDistance, const std::initializer_list<std::string_view> layerNames) const
    {
        return CapsuleCastWithMask(ray, radius, height, rotation, maxDistance, _collisionLayers.BuildMask(layerNames));
    }

    std::optional<CastHit> PhysicsService::BoxCast(const math::Ray& ray, const math::Vector3& halfExtents,
        const glm::quat& rotation, const f32 maxDistance) const
    {
        return BoxCastWithMask(ray, halfExtents, rotation, maxDistance, std::nullopt);
    }

    std::optional<CastHit> PhysicsService::BoxCast(const math::Ray& ray, const math::Vector3& halfExtents,
        const glm::quat& rotation, const f32 maxDistance, const std::initializer_list<std::string_view> layerNames) const
    {
        return BoxCastWithMask(ray, halfExtents, rotation, maxDistance, _collisionLayers.BuildMask(layerNames));
    }

    namespace
    {
        std::optional<math::Ray> GetUnitCastRay(const math::Ray& ray, const f32 maxDistance, const std::optional<u32> layerMask)
        {
            if (layerMask == 0 || !std::isfinite(maxDistance) || maxDistance <= 0.0f) return std::nullopt;
            if (!IsFinite(ray.Origin) || !IsFinite(ray.Direction)) return std::nullopt;

            const auto& direction = ray.Direction;
            const f64 length = std::hypot(static_cast<f64>(direction.x), direction.y, direction.z);
            if (length == 0.0) return std::nullopt;

            return math::Ray{ray.Origin, {
                static_cast<f32>(direction.x / length),
                static_cast<f32>(direction.y / length),
                static_cast<f32>(direction.z / length)
            }};
        }
    }

    std::optional<CastHit> PhysicsService::CastWithMask(const math::Ray& ray, const f32 maxDistance,
        const std::optional<u32> layerMask, const std::optional<f32> sphereRadius) const
    {
        if (sphereRadius && !IsValidQueryRadius(*sphereRadius)) return std::nullopt;
        const auto unitRay = GetUnitCastRay(ray, maxDistance, layerMask);
        if (!unitRay) return std::nullopt;

        return ResolveCastEntity(sphereRadius
            ? _backend->SphereCast(*unitRay, *sphereRadius, maxDistance, layerMask)
            : _backend->Raycast(*unitRay, maxDistance, layerMask));
    }

    std::optional<CastHit> PhysicsService::CapsuleCastWithMask(const math::Ray& ray, const f32 radius, const f32 height,
        const glm::quat& rotation, const f32 maxDistance, const std::optional<u32> layerMask) const
    {
        const auto cylinderHalfHeight = GetCapsuleCylinderHalfHeight(radius, height, rotation);
        if (!cylinderHalfHeight) return std::nullopt;
        const auto unitRay = GetUnitCastRay(ray, maxDistance, layerMask);
        if (!unitRay) return std::nullopt;

        return ResolveCastEntity(*cylinderHalfHeight > 0.0f
            ? _backend->CapsuleCast(*unitRay, radius, *cylinderHalfHeight, rotation, maxDistance, layerMask)
            : _backend->SphereCast(*unitRay, radius, maxDistance, layerMask));
    }

    std::optional<CastHit> PhysicsService::BoxCastWithMask(const math::Ray& ray, const math::Vector3& halfExtents,
        const glm::quat& rotation, const f32 maxDistance, const std::optional<u32> layerMask) const
    {
        if (!IsValidHalfExtents(halfExtents) || !IsUnitRotation(rotation)) return std::nullopt;
        const auto unitRay = GetUnitCastRay(ray, maxDistance, layerMask);
        if (!unitRay) return std::nullopt;

        return ResolveCastEntity(_backend->BoxCast(*unitRay, halfExtents, rotation, maxDistance, layerMask));
    }

    std::vector<RaycastHit> PhysicsService::RaycastAllWithMask(const math::Ray& ray, const f32 maxDistance,
        const std::optional<u32> layerMask) const
    {
        const auto unitRay = GetUnitCastRay(ray, maxDistance, layerMask);
        if (!unitRay) return {};

        const auto hits = _backend->RaycastAll(*unitRay, maxDistance, layerMask);
        std::vector<RaycastHit> result;
        result.reserve(hits.size());
        for (const auto& hit : hits) result.push_back(ResolveCastEntity(hit));
        return result;
    }

    CastHit PhysicsService::ResolveCastEntity(const internal::BodyCastHit& result) const
    {
        auto hit = result.Hit;
        hit.Entity = _syncContext.GetHitEntity(hit.Body, result.ShapeId);
        return hit;
    }

    std::optional<CastHit> PhysicsService::ResolveCastEntity(const std::optional<internal::BodyCastHit>& result) const
    {
        if (!result) return std::nullopt;
        return ResolveCastEntity(*result);
    }

    std::vector<OverlapHit> PhysicsService::OverlapSphere(const math::Vector3& center, const f32 radius) const
    {
        return OverlapSphereWithMask(center, radius, std::nullopt);
    }

    std::vector<OverlapHit> PhysicsService::OverlapSphere(const math::Vector3& center, const f32 radius,
        const std::initializer_list<std::string_view> layerNames) const
    {
        return OverlapSphereWithMask(center, radius, _collisionLayers.BuildMask(layerNames));
    }

    std::vector<OverlapHit> PhysicsService::OverlapSphereWithMask(const math::Vector3& center, const f32 radius,
        const std::optional<u32> layerMask) const
    {
        if (layerMask == 0 || !IsValidQueryRadius(radius) || !IsFinite(center)) return {};

        return ResolveOverlapEntities(_backend->OverlapSphere(center, radius, layerMask));
    }

    std::vector<OverlapHit> PhysicsService::OverlapCapsule(const math::Vector3& center, const f32 radius, const f32 height,
        const glm::quat& rotation) const
    {
        return OverlapCapsuleWithMask(center, radius, height, rotation, std::nullopt);
    }

    std::vector<OverlapHit> PhysicsService::OverlapCapsule(const math::Vector3& center, const f32 radius, const f32 height,
        const glm::quat& rotation, const std::initializer_list<std::string_view> layerNames) const
    {
        return OverlapCapsuleWithMask(center, radius, height, rotation, _collisionLayers.BuildMask(layerNames));
    }

    std::vector<OverlapHit> PhysicsService::OverlapCapsuleWithMask(const math::Vector3& center, const f32 radius, const f32 height,
        const glm::quat& rotation, const std::optional<u32> layerMask) const
    {
        if (layerMask == 0 || !IsFinite(center)) return {};
        const auto cylinderHalfHeight = GetCapsuleCylinderHalfHeight(radius, height, rotation);
        if (!cylinderHalfHeight) return {};

        return ResolveOverlapEntities(*cylinderHalfHeight > 0.0f
            ? _backend->OverlapCapsule(center, radius, *cylinderHalfHeight, rotation, layerMask)
            : _backend->OverlapSphere(center, radius, layerMask));
    }

    std::vector<OverlapHit> PhysicsService::OverlapBox(const math::Vector3& center, const math::Vector3& halfExtents,
        const glm::quat& rotation) const
    {
        return OverlapBoxWithMask(center, halfExtents, rotation, std::nullopt);
    }

    std::vector<OverlapHit> PhysicsService::OverlapBox(const math::Vector3& center, const math::Vector3& halfExtents,
        const glm::quat& rotation, const std::initializer_list<std::string_view> layerNames) const
    {
        return OverlapBoxWithMask(center, halfExtents, rotation, _collisionLayers.BuildMask(layerNames));
    }

    std::vector<OverlapHit> PhysicsService::OverlapBoxWithMask(const math::Vector3& center, const math::Vector3& halfExtents,
        const glm::quat& rotation, const std::optional<u32> layerMask) const
    {
        if (layerMask == 0 || !IsFinite(center) || !IsValidHalfExtents(halfExtents) || !IsUnitRotation(rotation)) return {};
        return ResolveOverlapEntities(_backend->OverlapBox(center, halfExtents, rotation, layerMask));
    }

    std::vector<OverlapHit> PhysicsService::ResolveOverlapEntities(const std::vector<BodyHandle>& bodies) const
    {
        std::vector<OverlapHit> hits;
        hits.reserve(bodies.size());
        for (const auto body : bodies)
            hits.push_back({body, ResolveColliderEntity(body)});
        return hits;
    }

    ecs::Entity PhysicsService::ResolveColliderEntity(const BodyHandle body) const
    {
        const auto owner = _syncContext.GetColliderOwner(body);
        return owner.Removed ? ecs::NULL_ENTITY : owner.Entity;
    }
}
