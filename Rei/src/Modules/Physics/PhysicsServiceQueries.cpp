#include "pch.h"
#include "PhysicsService.h"
#include "Backend/IPhysicsBackend.h"
#include "Queries/CastValidation.h"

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

    std::optional<CastHit> PhysicsService::CastWithMask(const math::Ray& ray, const f32 maxDistance,
        const std::optional<u32> layerMask, const std::optional<f32> sphereRadius) const
    {
        const auto unitRay = sphereRadius ? ValidateSphereCast(ray, *sphereRadius, maxDistance, layerMask)
            : GetUnitCastRay(ray, maxDistance, layerMask);
        if (!unitRay) return std::nullopt;

        return ResolveCastEntity(sphereRadius
            ? _backend->SphereCast(*unitRay, *sphereRadius, maxDistance, layerMask)
            : _backend->Raycast(*unitRay, maxDistance, layerMask));
    }

    std::optional<CastHit> PhysicsService::CapsuleCastWithMask(const math::Ray& ray, const f32 radius, const f32 height,
        const glm::quat& rotation, const f32 maxDistance, const std::optional<u32> layerMask) const
    {
        const auto geometry = ValidateCapsuleCast(ray, radius, height, rotation, maxDistance, layerMask);
        if (!geometry) return std::nullopt;

        return ResolveCastEntity(geometry->CylinderHalfHeight > 0.0f
            ? _backend->CapsuleCast(geometry->Ray, radius, geometry->CylinderHalfHeight, rotation, maxDistance, layerMask)
            : _backend->SphereCast(geometry->Ray, radius, maxDistance, layerMask));
    }

    std::optional<CastHit> PhysicsService::BoxCastWithMask(const math::Ray& ray, const math::Vector3& halfExtents,
        const glm::quat& rotation, const f32 maxDistance, const std::optional<u32> layerMask) const
    {
        const auto unitRay = ValidateBoxCast(ray, halfExtents, rotation, maxDistance, layerMask);
        if (!unitRay) return std::nullopt;

        return ResolveCastEntity(_backend->BoxCast(*unitRay, halfExtents, rotation, maxDistance, layerMask));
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

    std::vector<OverlapHit> PhysicsService::ResolveOverlapEntities(const std::vector<internal::BodyOverlapHit>& overlaps) const
    {
        std::vector<OverlapHit> hits;
        hits.reserve(overlaps.size());
        for (const auto& overlap : overlaps)
            hits.push_back({overlap.Body, _syncContext.GetHitEntity(overlap.Body, overlap.ShapeId)});
        return hits;
    }
}
