#pragma once

#include <initializer_list>
#include <optional>
#include <string_view>
#include <vector>

#include "Common/Math/Ray.h"
#include "Layers/LayerMask.h"
#include "Queries/OverlapHit.h"
#include "Queries/RaycastHit.h"

namespace rei::physics
{
    namespace internal { class PhysicsSimulation; }

    class PhysicsService
    {
    public:
        // Resolve project layer names once and reuse the mask in this project.
        // Unknown names are ignored. An empty mask matches no layer.
        REI_API LayerMask GetLayerMask(std::initializer_list<std::string_view> layerNames) const;

        // Returns the nearest hit within maxDistance in world units. Direction need not be normalized.
        // By default, skips Ignore Raycast. Explicit names match project layers exactly. Unknown names are ignored.
        // A ray starting inside a box hits at its origin. A miss or invalid input returns no hit.
        REI_API std::optional<RaycastHit> Raycast(const math::Ray& ray, f32 maxDistance) const;
        REI_API std::optional<RaycastHit> Raycast(const math::Ray& ray, f32 maxDistance, std::initializer_list<std::string_view> layerNames) const;
        REI_API std::optional<RaycastHit> Raycast(const math::Ray& ray, f32 maxDistance, LayerMask layerMask) const;
        // All hits in ascending distance, including separate hits on shapes of the same body.
        REI_API std::vector<RaycastHit> RaycastAll(const math::Ray& ray, f32 maxDistance) const;
        REI_API std::vector<RaycastHit> RaycastAll(const math::Ray& ray, f32 maxDistance, std::initializer_list<std::string_view> layerNames) const;
        REI_API std::vector<RaycastHit> RaycastAll(const math::Ray& ray, f32 maxDistance, LayerMask layerMask) const;
        REI_API std::vector<CastHit> SphereCastAll(const math::Ray& ray, f32 radius, f32 maxDistance) const;
        REI_API std::vector<CastHit> SphereCastAll(const math::Ray& ray, f32 radius,
            f32 maxDistance, std::initializer_list<std::string_view> layerNames) const;
        REI_API std::vector<CastHit> SphereCastAll(const math::Ray& ray, f32 radius,
            f32 maxDistance, LayerMask layerMask) const;
        REI_API std::vector<CastHit> CapsuleCastAll(const math::Ray& ray, f32 radius, f32 height, const glm::quat& rotation, f32 maxDistance) const;
        REI_API std::vector<CastHit> CapsuleCastAll(const math::Ray& ray, f32 radius, f32 height, const glm::quat& rotation,
            f32 maxDistance, std::initializer_list<std::string_view> layerNames) const;
        REI_API std::vector<CastHit> CapsuleCastAll(const math::Ray& ray, f32 radius, f32 height, const glm::quat& rotation,
            f32 maxDistance, LayerMask layerMask) const;
        REI_API std::vector<CastHit> BoxCastAll(const math::Ray& ray, const math::Vector3& halfExtents, const glm::quat& rotation, f32 maxDistance) const;
        REI_API std::vector<CastHit> BoxCastAll(const math::Ray& ray, const math::Vector3& halfExtents, const glm::quat& rotation,
            f32 maxDistance, std::initializer_list<std::string_view> layerNames) const;
        REI_API std::vector<CastHit> BoxCastAll(const math::Ray& ray, const math::Vector3& halfExtents, const glm::quat& rotation,
            f32 maxDistance, LayerMask layerMask) const;

        // Position is on the hit collider. Distance is how far the sphere's center travels, or zero for an initial overlap.
        REI_API std::optional<CastHit> SphereCast(const math::Ray& ray, f32 radius, f32 maxDistance) const;
        REI_API std::optional<CastHit> SphereCast(const math::Ray& ray, f32 radius, f32 maxDistance,
            std::initializer_list<std::string_view> layerNames) const;
        REI_API std::optional<CastHit> SphereCast(const math::Ray& ray, f32 radius, f32 maxDistance,
            LayerMask layerMask) const;

        // Origin is the capsule center. Rotation orients its local Y axis. Height includes both caps.
        // Returns the nearest hit with the same layer and distance rules as SphereCast.
        REI_API std::optional<CastHit> CapsuleCast(const math::Ray& ray, f32 radius, f32 height,
            const glm::quat& rotation, f32 maxDistance) const;
        REI_API std::optional<CastHit> CapsuleCast(const math::Ray& ray, f32 radius, f32 height,
            const glm::quat& rotation, f32 maxDistance, std::initializer_list<std::string_view> layerNames) const;
        REI_API std::optional<CastHit> CapsuleCast(const math::Ray& ray, f32 radius, f32 height,
            const glm::quat& rotation, f32 maxDistance, LayerMask layerMask) const;

        // Origin is the box center. Half extents are local. Orientation stays fixed over the sweep.
        // Layer and distance rules match SphereCast.
        REI_API std::optional<CastHit> BoxCast(const math::Ray& ray, const math::Vector3& halfExtents,
            const glm::quat& rotation, f32 maxDistance) const;
        REI_API std::optional<CastHit> BoxCast(const math::Ray& ray, const math::Vector3& halfExtents,
            const glm::quat& rotation, f32 maxDistance, std::initializer_list<std::string_view> layerNames) const;
        REI_API std::optional<CastHit> BoxCast(const math::Ray& ray, const math::Vector3& halfExtents,
            const glm::quat& rotation, f32 maxDistance, LayerMask layerMask) const;

        // Returns each overlapping collider once. Colliders of the same body can appear separately.
        // Without a layer list, checks all layers.
        REI_API std::vector<OverlapHit> OverlapSphere(const math::Vector3& center, f32 radius) const;
        REI_API std::vector<OverlapHit> OverlapSphere(const math::Vector3& center, f32 radius,
            std::initializer_list<std::string_view> layerNames) const;
        REI_API std::vector<OverlapHit> OverlapSphere(const math::Vector3& center, f32 radius,
            LayerMask layerMask) const;

        // Height includes both caps. Rotation orients the local Y axis. Layer rules match OverlapSphere.
        REI_API std::vector<OverlapHit> OverlapCapsule(const math::Vector3& center, f32 radius, f32 height,
            const glm::quat& rotation) const;
        REI_API std::vector<OverlapHit> OverlapCapsule(const math::Vector3& center, f32 radius, f32 height,
            const glm::quat& rotation, std::initializer_list<std::string_view> layerNames) const;
        REI_API std::vector<OverlapHit> OverlapCapsule(const math::Vector3& center, f32 radius, f32 height,
            const glm::quat& rotation, LayerMask layerMask) const;

        // Half extents are local. Layer rules match OverlapSphere.
        REI_API std::vector<OverlapHit> OverlapBox(const math::Vector3& center, const math::Vector3& halfExtents,
            const glm::quat& rotation) const;
        REI_API std::vector<OverlapHit> OverlapBox(const math::Vector3& center, const math::Vector3& halfExtents,
            const glm::quat& rotation, std::initializer_list<std::string_view> layerNames) const;
        REI_API std::vector<OverlapHit> OverlapBox(const math::Vector3& center, const math::Vector3& halfExtents,
            const glm::quat& rotation, LayerMask layerMask) const;

    private:
        friend class internal::PhysicsSimulation;
        explicit PhysicsService(const internal::PhysicsSimulation& simulation) : _simulation(simulation) {}

        const internal::PhysicsSimulation& _simulation;
    };
}
