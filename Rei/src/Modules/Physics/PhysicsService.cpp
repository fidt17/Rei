#include "pch.h"
#include "PhysicsService.h"

#include "PhysicsSimulation.h"

namespace rei::physics
{
    namespace
    {
        CastHit ToPublicHit(const internal::SimulationCastHit& hit)
        {
            return {.Position = hit.Position, .Distance = hit.Distance, .Entity = hit.Entity, .Normal = hit.Normal};
        }

        OverlapHit ToPublicHit(const internal::SimulationOverlapHit& hit)
        {
            return {.Entity = hit.Entity};
        }

        std::optional<CastHit> ToPublicHit(const std::optional<internal::SimulationCastHit>& hit)
        {
            if (!hit) return std::nullopt;
            return ToPublicHit(*hit);
        }

        template <typename Hit>
        auto ToPublicHit(const std::vector<Hit>& hits)
        {
            std::vector<decltype(ToPublicHit(hits.front()))> result;
            result.reserve(hits.size());
            for (const auto& hit : hits) result.push_back(ToPublicHit(hit));
            return result;
        }
    }

    std::optional<RaycastHit> PhysicsService::Raycast(const math::Ray& ray, f32 maxDistance) const
    {
        return ToPublicHit(_simulation.Raycast(ray, maxDistance));
    }

    std::optional<RaycastHit> PhysicsService::Raycast(const math::Ray& ray, f32 maxDistance, std::initializer_list<std::string_view> layerNames) const
    {
        return ToPublicHit(_simulation.Raycast(ray, maxDistance, layerNames));
    }

    std::vector<RaycastHit> PhysicsService::RaycastAll(const math::Ray& ray, f32 maxDistance) const
    {
        return ToPublicHit(_simulation.RaycastAll(ray, maxDistance));
    }

    std::vector<RaycastHit> PhysicsService::RaycastAll(const math::Ray& ray, f32 maxDistance, std::initializer_list<std::string_view> layerNames) const
    {
        return ToPublicHit(_simulation.RaycastAll(ray, maxDistance, layerNames));
    }

    std::vector<CastHit> PhysicsService::SphereCastAll(const math::Ray& ray, f32 radius, f32 maxDistance) const
    {
        return ToPublicHit(_simulation.SphereCastAll(ray, radius, maxDistance));
    }

    std::vector<CastHit> PhysicsService::SphereCastAll(const math::Ray& ray, f32 radius,
        f32 maxDistance, std::initializer_list<std::string_view> layerNames) const
    {
        return ToPublicHit(_simulation.SphereCastAll(ray, radius, maxDistance, layerNames));
    }

    std::vector<CastHit> PhysicsService::CapsuleCastAll(const math::Ray& ray, f32 radius, f32 height, const glm::quat& rotation, f32 maxDistance) const
    {
        return ToPublicHit(_simulation.CapsuleCastAll(ray, radius, height, rotation, maxDistance));
    }

    std::vector<CastHit> PhysicsService::CapsuleCastAll(const math::Ray& ray, f32 radius, f32 height, const glm::quat& rotation,
        f32 maxDistance, std::initializer_list<std::string_view> layerNames) const
    {
        return ToPublicHit(_simulation.CapsuleCastAll(ray, radius, height, rotation, maxDistance, layerNames));
    }

    std::vector<CastHit> PhysicsService::BoxCastAll(const math::Ray& ray, const math::Vector3& halfExtents, const glm::quat& rotation, f32 maxDistance) const
    {
        return ToPublicHit(_simulation.BoxCastAll(ray, halfExtents, rotation, maxDistance));
    }

    std::vector<CastHit> PhysicsService::BoxCastAll(const math::Ray& ray, const math::Vector3& halfExtents, const glm::quat& rotation,
        f32 maxDistance, std::initializer_list<std::string_view> layerNames) const
    {
        return ToPublicHit(_simulation.BoxCastAll(ray, halfExtents, rotation, maxDistance, layerNames));
    }

    std::optional<CastHit> PhysicsService::SphereCast(const math::Ray& ray, f32 radius, f32 maxDistance) const
    {
        return ToPublicHit(_simulation.SphereCast(ray, radius, maxDistance));
    }

    std::optional<CastHit> PhysicsService::SphereCast(const math::Ray& ray, f32 radius, f32 maxDistance,
        std::initializer_list<std::string_view> layerNames) const
    {
        return ToPublicHit(_simulation.SphereCast(ray, radius, maxDistance, layerNames));
    }

    std::optional<CastHit> PhysicsService::CapsuleCast(const math::Ray& ray, f32 radius, f32 height,
        const glm::quat& rotation, f32 maxDistance) const
    {
        return ToPublicHit(_simulation.CapsuleCast(ray, radius, height, rotation, maxDistance));
    }

    std::optional<CastHit> PhysicsService::CapsuleCast(const math::Ray& ray, f32 radius, f32 height,
        const glm::quat& rotation, f32 maxDistance, std::initializer_list<std::string_view> layerNames) const
    {
        return ToPublicHit(_simulation.CapsuleCast(ray, radius, height, rotation, maxDistance, layerNames));
    }

    std::optional<CastHit> PhysicsService::BoxCast(const math::Ray& ray, const math::Vector3& halfExtents,
        const glm::quat& rotation, f32 maxDistance) const
    {
        return ToPublicHit(_simulation.BoxCast(ray, halfExtents, rotation, maxDistance));
    }

    std::optional<CastHit> PhysicsService::BoxCast(const math::Ray& ray, const math::Vector3& halfExtents,
        const glm::quat& rotation, f32 maxDistance, std::initializer_list<std::string_view> layerNames) const
    {
        return ToPublicHit(_simulation.BoxCast(ray, halfExtents, rotation, maxDistance, layerNames));
    }

    std::vector<OverlapHit> PhysicsService::OverlapSphere(const math::Vector3& center, f32 radius) const
    {
        return ToPublicHit(_simulation.OverlapSphere(center, radius));
    }

    std::vector<OverlapHit> PhysicsService::OverlapSphere(const math::Vector3& center, f32 radius,
        std::initializer_list<std::string_view> layerNames) const
    {
        return ToPublicHit(_simulation.OverlapSphere(center, radius, layerNames));
    }

    std::vector<OverlapHit> PhysicsService::OverlapCapsule(const math::Vector3& center, f32 radius, f32 height,
        const glm::quat& rotation) const
    {
        return ToPublicHit(_simulation.OverlapCapsule(center, radius, height, rotation));
    }

    std::vector<OverlapHit> PhysicsService::OverlapCapsule(const math::Vector3& center, f32 radius, f32 height,
        const glm::quat& rotation, std::initializer_list<std::string_view> layerNames) const
    {
        return ToPublicHit(_simulation.OverlapCapsule(center, radius, height, rotation, layerNames));
    }

    std::vector<OverlapHit> PhysicsService::OverlapBox(const math::Vector3& center, const math::Vector3& halfExtents,
        const glm::quat& rotation) const
    {
        return ToPublicHit(_simulation.OverlapBox(center, halfExtents, rotation));
    }

    std::vector<OverlapHit> PhysicsService::OverlapBox(const math::Vector3& center, const math::Vector3& halfExtents,
        const glm::quat& rotation, std::initializer_list<std::string_view> layerNames) const
    {
        return ToPublicHit(_simulation.OverlapBox(center, halfExtents, rotation, layerNames));
    }
}
