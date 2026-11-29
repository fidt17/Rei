#include "pch.h"
#include "PhysicsSimulation.h"
#include "Backend/IPhysicsBackend.h"
#include "Queries/CastValidation.h"

namespace rei::physics::internal
{
    std::optional<SimulationCastHit> PhysicsSimulation::Raycast(const math::Ray& ray, const f32 maxDistance) const
    {
        return CastWithMask(ray, maxDistance, std::nullopt);
    }

    std::optional<SimulationCastHit> PhysicsSimulation::Raycast(const math::Ray& ray, const f32 maxDistance,
        const std::initializer_list<std::string_view> layerNames) const
    {
        return CastWithMask(ray, maxDistance, _collisionLayers.BuildMask(layerNames));
    }

    std::optional<SimulationCastHit> PhysicsSimulation::SphereCast(const math::Ray& ray, const f32 radius, const f32 maxDistance) const
    {
        return CastWithMask(ray, maxDistance, std::nullopt, radius);
    }

    std::optional<SimulationCastHit> PhysicsSimulation::SphereCast(const math::Ray& ray, const f32 radius, const f32 maxDistance,
        const std::initializer_list<std::string_view> layerNames) const
    {
        return CastWithMask(ray, maxDistance, _collisionLayers.BuildMask(layerNames), radius);
    }

    std::optional<SimulationCastHit> PhysicsSimulation::CapsuleCast(const math::Ray& ray, const f32 radius, const f32 height,
        const glm::quat& rotation, const f32 maxDistance) const
    {
        return CapsuleCastWithMask(ray, radius, height, rotation, maxDistance, std::nullopt);
    }

    std::optional<SimulationCastHit> PhysicsSimulation::CapsuleCast(const math::Ray& ray, const f32 radius, const f32 height,
        const glm::quat& rotation, const f32 maxDistance, const std::initializer_list<std::string_view> layerNames) const
    {
        return CapsuleCastWithMask(ray, radius, height, rotation, maxDistance, _collisionLayers.BuildMask(layerNames));
    }

    std::optional<SimulationCastHit> PhysicsSimulation::BoxCast(const math::Ray& ray, const math::Vector3& halfExtents,
        const glm::quat& rotation, const f32 maxDistance) const
    {
        return BoxCastWithMask(ray, halfExtents, rotation, maxDistance, std::nullopt);
    }

    std::optional<SimulationCastHit> PhysicsSimulation::BoxCast(const math::Ray& ray, const math::Vector3& halfExtents,
        const glm::quat& rotation, const f32 maxDistance, const std::initializer_list<std::string_view> layerNames) const
    {
        return BoxCastWithMask(ray, halfExtents, rotation, maxDistance, _collisionLayers.BuildMask(layerNames));
    }

    std::optional<SimulationCastHit> PhysicsSimulation::CastWithMask(const math::Ray& ray, const f32 maxDistance,
        const std::optional<u32> layerMask, const std::optional<f32> sphereRadius) const
    {
        const auto unitRay = sphereRadius ? ValidateSphereCast(ray, *sphereRadius, maxDistance, layerMask)
            : GetUnitCastRay(ray, maxDistance, layerMask);
        if (!unitRay) return std::nullopt;

        return ResolveCastEntity(sphereRadius
            ? _backend->SphereCast(*unitRay, *sphereRadius, maxDistance, layerMask)
            : _backend->Raycast(*unitRay, maxDistance, layerMask));
    }

    std::optional<SimulationCastHit> PhysicsSimulation::CapsuleCastWithMask(const math::Ray& ray, const f32 radius, const f32 height,
        const glm::quat& rotation, const f32 maxDistance, const std::optional<u32> layerMask) const
    {
        const auto geometry = ValidateCapsuleCast(ray, radius, height, rotation, maxDistance, layerMask);
        if (!geometry) return std::nullopt;

        return ResolveCastEntity(geometry->CylinderHalfHeight > 0.0f
            ? _backend->CapsuleCast(geometry->Ray, radius, geometry->CylinderHalfHeight, rotation, maxDistance, layerMask)
            : _backend->SphereCast(geometry->Ray, radius, maxDistance, layerMask));
    }

    std::optional<SimulationCastHit> PhysicsSimulation::BoxCastWithMask(const math::Ray& ray, const math::Vector3& halfExtents,
        const glm::quat& rotation, const f32 maxDistance, const std::optional<u32> layerMask) const
    {
        const auto unitRay = ValidateBoxCast(ray, halfExtents, rotation, maxDistance, layerMask);
        if (!unitRay) return std::nullopt;

        return ResolveCastEntity(_backend->BoxCast(*unitRay, halfExtents, rotation, maxDistance, layerMask));
    }

    SimulationCastHit PhysicsSimulation::ResolveCastEntity(const BodyCastHit& result) const
    {
        auto hit = result.Hit;
        hit.Entity = _syncContext.GetHitEntity(hit.Body, result.ShapeId);
        return hit;
    }

    std::optional<SimulationCastHit> PhysicsSimulation::ResolveCastEntity(const std::optional<BodyCastHit>& result) const
    {
        if (!result) return std::nullopt;
        return ResolveCastEntity(*result);
    }

    std::vector<SimulationOverlapHit> PhysicsSimulation::OverlapSphere(const math::Vector3& center, const f32 radius) const
    {
        return OverlapSphereWithMask(center, radius, std::nullopt);
    }

    std::vector<SimulationOverlapHit> PhysicsSimulation::OverlapSphere(const math::Vector3& center, const f32 radius,
        const std::initializer_list<std::string_view> layerNames) const
    {
        return OverlapSphereWithMask(center, radius, _collisionLayers.BuildMask(layerNames));
    }

    std::vector<SimulationOverlapHit> PhysicsSimulation::OverlapSphereWithMask(const math::Vector3& center, const f32 radius,
        const std::optional<u32> layerMask) const
    {
        if (layerMask == 0 || !IsValidQueryRadius(radius) || !IsFinite(center)) return {};

        return ResolveOverlapEntities(_backend->OverlapSphere(center, radius, layerMask));
    }

    std::vector<SimulationOverlapHit> PhysicsSimulation::OverlapCapsule(const math::Vector3& center, const f32 radius, const f32 height,
        const glm::quat& rotation) const
    {
        return OverlapCapsuleWithMask(center, radius, height, rotation, std::nullopt);
    }

    std::vector<SimulationOverlapHit> PhysicsSimulation::OverlapCapsule(const math::Vector3& center, const f32 radius, const f32 height,
        const glm::quat& rotation, const std::initializer_list<std::string_view> layerNames) const
    {
        return OverlapCapsuleWithMask(center, radius, height, rotation, _collisionLayers.BuildMask(layerNames));
    }

    std::vector<SimulationOverlapHit> PhysicsSimulation::OverlapCapsuleWithMask(const math::Vector3& center, const f32 radius, const f32 height,
        const glm::quat& rotation, const std::optional<u32> layerMask) const
    {
        if (layerMask == 0 || !IsFinite(center)) return {};
        const auto cylinderHalfHeight = GetCapsuleCylinderHalfHeight(radius, height, rotation);
        if (!cylinderHalfHeight) return {};

        return ResolveOverlapEntities(*cylinderHalfHeight > 0.0f
            ? _backend->OverlapCapsule(center, radius, *cylinderHalfHeight, rotation, layerMask)
            : _backend->OverlapSphere(center, radius, layerMask));
    }

    std::vector<SimulationOverlapHit> PhysicsSimulation::OverlapBox(const math::Vector3& center, const math::Vector3& halfExtents,
        const glm::quat& rotation) const
    {
        return OverlapBoxWithMask(center, halfExtents, rotation, std::nullopt);
    }

    std::vector<SimulationOverlapHit> PhysicsSimulation::OverlapBox(const math::Vector3& center, const math::Vector3& halfExtents,
        const glm::quat& rotation, const std::initializer_list<std::string_view> layerNames) const
    {
        return OverlapBoxWithMask(center, halfExtents, rotation, _collisionLayers.BuildMask(layerNames));
    }

    std::vector<SimulationOverlapHit> PhysicsSimulation::OverlapBoxWithMask(const math::Vector3& center, const math::Vector3& halfExtents,
        const glm::quat& rotation, const std::optional<u32> layerMask) const
    {
        if (layerMask == 0 || !IsFinite(center) || !IsValidHalfExtents(halfExtents) || !IsUnitRotation(rotation)) return {};
        return ResolveOverlapEntities(_backend->OverlapBox(center, halfExtents, rotation, layerMask));
    }

    std::vector<SimulationOverlapHit> PhysicsSimulation::ResolveOverlapEntities(const std::vector<BodyOverlapHit>& overlaps) const
    {
        std::vector<SimulationOverlapHit> hits;
        hits.reserve(overlaps.size());
        for (const auto& overlap : overlaps)
            hits.push_back({overlap.Body, _syncContext.GetHitEntity(overlap.Body, overlap.ShapeId)});
        return hits;
    }
}
