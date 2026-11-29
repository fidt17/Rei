#include "pch.h"
#include "PhysicsSimulation.h"
#include "Backend/IPhysicsBackend.h"
#include "Queries/CastValidation.h"

namespace rei::physics::internal
{
    std::vector<SimulationCastHit> PhysicsSimulation::RaycastAll(const math::Ray& ray, const f32 maxDistance,
        const std::initializer_list<std::string_view> layerNames) const
    {
        return RaycastAll(ray, maxDistance, BuildLayerMask(layerNames));
    }

    std::vector<SimulationCastHit> PhysicsSimulation::RaycastAll(const math::Ray& ray, const f32 maxDistance,
        const std::optional<u32> layerMask) const
    {
        const auto unitRay = GetUnitCastRay(ray, maxDistance, layerMask);
        if (!unitRay) return {};

        return ResolveCastEntities(_backend->RaycastAll(*unitRay, maxDistance, layerMask));
    }

    std::vector<SimulationCastHit> PhysicsSimulation::SphereCastAll(const math::Ray& ray, const f32 radius,
        const f32 maxDistance, const std::initializer_list<std::string_view> layerNames) const
    {
        return SphereCastAll(ray, radius, maxDistance, BuildLayerMask(layerNames));
    }

    std::vector<SimulationCastHit> PhysicsSimulation::CapsuleCastAll(const math::Ray& ray, const f32 radius, const f32 height, const glm::quat& rotation,
        const f32 maxDistance, const std::initializer_list<std::string_view> layerNames) const
    {
        return CapsuleCastAll(ray, radius, height, rotation, maxDistance, BuildLayerMask(layerNames));
    }

    std::vector<SimulationCastHit> PhysicsSimulation::BoxCastAll(const math::Ray& ray, const math::Vector3& halfExtents, const glm::quat& rotation,
        const f32 maxDistance, const std::initializer_list<std::string_view> layerNames) const
    {
        return BoxCastAll(ray, halfExtents, rotation, maxDistance, BuildLayerMask(layerNames));
    }

    std::vector<SimulationCastHit> PhysicsSimulation::SphereCastAll(const math::Ray& ray, const f32 radius, const f32 maxDistance,
        const std::optional<u32> layerMask) const
    {
        const auto unitRay = ValidateSphereCast(ray, radius, maxDistance, layerMask);
        if (!unitRay) return {};

        return ResolveCastEntities(_backend->SphereCastAll(*unitRay, radius, maxDistance, layerMask));
    }

    std::vector<SimulationCastHit> PhysicsSimulation::CapsuleCastAll(const math::Ray& ray, const f32 radius, const f32 height,
        const glm::quat& rotation, const f32 maxDistance, const std::optional<u32> layerMask) const
    {
        const auto geometry = ValidateCapsuleCast(ray, radius, height, rotation, maxDistance, layerMask);
        if (!geometry) return {};

        return ResolveCastEntities(geometry->CylinderHalfHeight > 0.0f
            ? _backend->CapsuleCastAll(geometry->Ray, radius, geometry->CylinderHalfHeight, rotation, maxDistance, layerMask)
            : _backend->SphereCastAll(geometry->Ray, radius, maxDistance, layerMask));
    }

    std::vector<SimulationCastHit> PhysicsSimulation::BoxCastAll(const math::Ray& ray, const math::Vector3& halfExtents,
        const glm::quat& rotation, const f32 maxDistance, const std::optional<u32> layerMask) const
    {
        const auto unitRay = ValidateBoxCast(ray, halfExtents, rotation, maxDistance, layerMask);
        if (!unitRay) return {};

        return ResolveCastEntities(_backend->BoxCastAll(*unitRay, halfExtents, rotation, maxDistance, layerMask));
    }

    std::vector<SimulationCastHit> PhysicsSimulation::ResolveCastEntities(const std::vector<BodyCastHit>& hits) const
    {
        std::vector<SimulationCastHit> result;
        result.reserve(hits.size());
        for (const auto& hit : hits) result.push_back(ResolveCastEntity(hit));
        return result;
    }
}
