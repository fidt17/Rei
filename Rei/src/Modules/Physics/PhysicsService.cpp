#include "pch.h"
#include "PhysicsService.h"
#include "PhysicsValidation.h"

#include <cmath>
#include <utility>

#include "Backend/IPhysicsBackend.h"
#include "Backend/Jolt/JoltPhysicsBackend.h"
#include "Common/Profiling/ProfileMarkers.h"

namespace rei::physics
{
    PhysicsService::PhysicsService(const PhysicsSettings& settings) :
        _settings(settings), _backend(internal::CreateJoltPhysicsBackend(settings))
    {
    }

    PhysicsService::PhysicsService(std::unique_ptr<internal::IPhysicsBackend> backend) : _backend(std::move(backend))
    {
    }

    PhysicsService::~PhysicsService() = default;

    bool PhysicsService::Configure(const PhysicsSettings& settings, const std::string_view rules)
    {
        if (_nextBodyId != 1 || !IsFinite(settings.Gravity) || settings.StepsPerSecond == 0 ||
            settings.StepsPerSecond > 1000 || settings.MaxStepsPerFrame == 0 || settings.MaxStepsPerFrame > 128 ||
            settings.MaxBodies == 0 || settings.MaxBodies > PhysicsSettings::MAX_PROJECT_BODIES ||
            settings.ObjectLayerCount < 32 || settings.ObjectLayerCount > 256) return false;

        auto backend = internal::CreateJoltPhysicsBackend(settings);
        CollisionLayerConfiguration layers;
        if (!layers.Configure(rules, *backend)) return false;
        _backend = std::move(backend);
        _collisionLayers = std::move(layers);
        _settings = settings;
        return true;
    }

    bool PhysicsService::ConfigureCollisionLayers(const std::string_view rules)
    {
        return _nextBodyId == 1 && _collisionLayers.Configure(rules, *_backend);
    }

    u8 PhysicsService::ResolveCollisionLayer(const i32 id) const
    {
        return _collisionLayers.Resolve(id);
    }

    std::vector<ColliderEvent> PhysicsService::DrainColliderEvents()
    {
        return _backend->DrainColliderEvents();
    }

    bool PhysicsService::Step(const f32 deltaSeconds)
    {
        if (!std::isfinite(deltaSeconds) || deltaSeconds <= 0.0f) return false;
        REI_PROFILE_SCOPE(profiling::markers::PHYSICS_STEP.Id);
        return _backend->Step(deltaSeconds);
    }

    std::optional<RaycastHit> PhysicsService::Raycast(const math::Ray& ray, const f32 maxDistance) const
    {
        return RaycastWithMask(ray, maxDistance, std::nullopt);
    }

    std::optional<RaycastHit> PhysicsService::Raycast(const math::Ray& ray, const f32 maxDistance,
        const std::initializer_list<std::string_view> layerNames) const
    {
        return RaycastWithMask(ray, maxDistance, _collisionLayers.BuildMask(layerNames));
    }

    std::optional<RaycastHit> PhysicsService::RaycastWithMask(const math::Ray& ray, const f32 maxDistance, const std::optional<u32> layerMask) const
    {
        if (layerMask == 0) return std::nullopt;
        if (!std::isfinite(maxDistance) || maxDistance <= 0.0f) return std::nullopt;
        if (!IsFinite(ray.Origin) || !IsFinite(ray.Direction)) return std::nullopt;

        const auto& direction = ray.Direction;
        const f64 length = std::hypot(static_cast<f64>(direction.x), direction.y, direction.z);
        if (length == 0.0) return std::nullopt;

        const math::Vector3 unitDirection{
            static_cast<f32>(direction.x / length),
            static_cast<f32>(direction.y / length),
            static_cast<f32>(direction.z / length)
        };
        auto hit = _backend->Raycast({ray.Origin, unitDirection}, maxDistance, layerMask);
        if (!hit) return std::nullopt;

        const auto owner = _syncContext.GetColliderOwner(hit->Body);
        if (!owner.Removed) hit->Entity = owner.Entity;
        return hit;
    }
}
