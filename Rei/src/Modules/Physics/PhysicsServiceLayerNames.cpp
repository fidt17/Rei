#include "pch.h"
#include "PhysicsService.h"

namespace rei::physics
{
    std::optional<RaycastHit> PhysicsService::Raycast(const math::Ray& ray, f32 maxDistance, std::initializer_list<std::string_view> layerNames) const
    {
        return Raycast(ray, maxDistance, GetLayerMask(layerNames));
    }

    std::vector<RaycastHit> PhysicsService::RaycastAll(const math::Ray& ray, f32 maxDistance, std::initializer_list<std::string_view> layerNames) const
    {
        return RaycastAll(ray, maxDistance, GetLayerMask(layerNames));
    }

    std::vector<CastHit> PhysicsService::SphereCastAll(const math::Ray& ray, f32 radius,
        f32 maxDistance, std::initializer_list<std::string_view> layerNames) const
    {
        return SphereCastAll(ray, radius, maxDistance, GetLayerMask(layerNames));
    }

    std::vector<CastHit> PhysicsService::CapsuleCastAll(const math::Ray& ray, f32 radius, f32 height, const glm::quat& rotation,
        f32 maxDistance, std::initializer_list<std::string_view> layerNames) const
    {
        return CapsuleCastAll(ray, radius, height, rotation, maxDistance, GetLayerMask(layerNames));
    }

    std::vector<CastHit> PhysicsService::BoxCastAll(const math::Ray& ray, const math::Vector3& halfExtents, const glm::quat& rotation,
        f32 maxDistance, std::initializer_list<std::string_view> layerNames) const
    {
        return BoxCastAll(ray, halfExtents, rotation, maxDistance, GetLayerMask(layerNames));
    }

    std::optional<CastHit> PhysicsService::SphereCast(const math::Ray& ray, f32 radius, f32 maxDistance,
        std::initializer_list<std::string_view> layerNames) const
    {
        return SphereCast(ray, radius, maxDistance, GetLayerMask(layerNames));
    }

    std::optional<CastHit> PhysicsService::CapsuleCast(const math::Ray& ray, f32 radius, f32 height,
        const glm::quat& rotation, f32 maxDistance, std::initializer_list<std::string_view> layerNames) const
    {
        return CapsuleCast(ray, radius, height, rotation, maxDistance, GetLayerMask(layerNames));
    }

    std::optional<CastHit> PhysicsService::BoxCast(const math::Ray& ray, const math::Vector3& halfExtents,
        const glm::quat& rotation, f32 maxDistance, std::initializer_list<std::string_view> layerNames) const
    {
        return BoxCast(ray, halfExtents, rotation, maxDistance, GetLayerMask(layerNames));
    }

    std::vector<OverlapHit> PhysicsService::OverlapSphere(const math::Vector3& center, f32 radius,
        std::initializer_list<std::string_view> layerNames) const
    {
        return OverlapSphere(center, radius, GetLayerMask(layerNames));
    }

    std::vector<OverlapHit> PhysicsService::OverlapCapsule(const math::Vector3& center, f32 radius, f32 height,
        const glm::quat& rotation, std::initializer_list<std::string_view> layerNames) const
    {
        return OverlapCapsule(center, radius, height, rotation, GetLayerMask(layerNames));
    }

    std::vector<OverlapHit> PhysicsService::OverlapBox(const math::Vector3& center, const math::Vector3& halfExtents,
        const glm::quat& rotation, std::initializer_list<std::string_view> layerNames) const
    {
        return OverlapBox(center, halfExtents, rotation, GetLayerMask(layerNames));
    }
}
