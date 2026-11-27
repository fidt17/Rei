#include "pch.h"
#include "PhysicsService.h"
#include "PhysicsValidation.h"

#include "Backend/IPhysicsBackend.h"

namespace rei::physics
{
    std::vector<RaycastHit> PhysicsService::RaycastAll(const math::Ray& ray, const f32 maxDistance) const
    {
        return RaycastAllWithMask(ray, maxDistance, std::nullopt);
    }

    std::vector<RaycastHit> PhysicsService::RaycastAll(const math::Ray& ray, const f32 maxDistance,
        const std::initializer_list<std::string_view> layerNames) const
    {
        return RaycastAllWithMask(ray, maxDistance, _collisionLayers.BuildMask(layerNames));
    }

    std::vector<RaycastHit> PhysicsService::RaycastAllWithMask(const math::Ray& ray, const f32 maxDistance,
        const std::optional<u32> layerMask) const
    {
        const auto unitRay = GetUnitCastRay(ray, maxDistance, layerMask);
        if (!unitRay) return {};

        return ResolveCastEntities(_backend->RaycastAll(*unitRay, maxDistance, layerMask));
    }

    std::vector<CastHit> PhysicsService::SphereCastAll(const math::Ray& ray, const f32 radius,
        const f32 maxDistance) const
    {
        return SphereCastAllWithMask(ray, radius, maxDistance, std::nullopt);
    }

    std::vector<CastHit> PhysicsService::SphereCastAll(const math::Ray& ray, const f32 radius,
        const f32 maxDistance, const std::initializer_list<std::string_view> layerNames) const
    {
        return SphereCastAllWithMask(ray, radius, maxDistance, _collisionLayers.BuildMask(layerNames));
    }

    std::vector<CastHit> PhysicsService::CapsuleCastAll(const math::Ray& ray, const f32 radius, const f32 height, const glm::quat& rotation,
        const f32 maxDistance) const
    {
        return CapsuleCastAllWithMask(ray, radius, height, rotation, maxDistance, std::nullopt);
    }

    std::vector<CastHit> PhysicsService::CapsuleCastAll(const math::Ray& ray, const f32 radius, const f32 height, const glm::quat& rotation,
        const f32 maxDistance, const std::initializer_list<std::string_view> layerNames) const
    {
        return CapsuleCastAllWithMask(ray, radius, height, rotation, maxDistance, _collisionLayers.BuildMask(layerNames));
    }

    std::vector<CastHit> PhysicsService::BoxCastAll(const math::Ray& ray, const math::Vector3& halfExtents, const glm::quat& rotation,
        const f32 maxDistance) const
    {
        return BoxCastAllWithMask(ray, halfExtents, rotation, maxDistance, std::nullopt);
    }

    std::vector<CastHit> PhysicsService::BoxCastAll(const math::Ray& ray, const math::Vector3& halfExtents, const glm::quat& rotation,
        const f32 maxDistance, const std::initializer_list<std::string_view> layerNames) const
    {
        return BoxCastAllWithMask(ray, halfExtents, rotation, maxDistance, _collisionLayers.BuildMask(layerNames));
    }

    std::vector<CastHit> PhysicsService::SphereCastAllWithMask(const math::Ray& ray, const f32 radius, const f32 maxDistance,
        const std::optional<u32> layerMask) const
    {
        if (!IsValidQueryRadius(radius)) return {};
        const auto unitRay = GetUnitCastRay(ray, maxDistance, layerMask);
        if (!unitRay) return {};

        return ResolveCastEntities(_backend->SphereCastAll(*unitRay, radius, maxDistance, layerMask));
    }

    std::vector<CastHit> PhysicsService::CapsuleCastAllWithMask(const math::Ray& ray, const f32 radius, const f32 height,
        const glm::quat& rotation, const f32 maxDistance, const std::optional<u32> layerMask) const
    {
        const auto cylinderHalfHeight = GetCapsuleCylinderHalfHeight(radius, height, rotation);
        if (!cylinderHalfHeight) return {};
        const auto unitRay = GetUnitCastRay(ray, maxDistance, layerMask);
        if (!unitRay) return {};

        return ResolveCastEntities(*cylinderHalfHeight > 0.0f
            ? _backend->CapsuleCastAll(*unitRay, radius, *cylinderHalfHeight, rotation, maxDistance, layerMask)
            : _backend->SphereCastAll(*unitRay, radius, maxDistance, layerMask));
    }

    std::vector<CastHit> PhysicsService::BoxCastAllWithMask(const math::Ray& ray, const math::Vector3& halfExtents,
        const glm::quat& rotation, const f32 maxDistance, const std::optional<u32> layerMask) const
    {
        if (!IsValidHalfExtents(halfExtents) || !IsUnitRotation(rotation)) return {};
        const auto unitRay = GetUnitCastRay(ray, maxDistance, layerMask);
        if (!unitRay) return {};

        return ResolveCastEntities(_backend->BoxCastAll(*unitRay, halfExtents, rotation, maxDistance, layerMask));
    }

    std::vector<CastHit> PhysicsService::ResolveCastEntities(const std::vector<internal::BodyCastHit>& hits) const
    {
        std::vector<CastHit> result;
        result.reserve(hits.size());
        for (const auto& hit : hits) result.push_back(ResolveCastEntity(hit));
        return result;
    }
}
