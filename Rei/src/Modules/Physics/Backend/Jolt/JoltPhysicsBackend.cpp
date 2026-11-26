#include "pch.h"
#include "JoltPhysicsBackendImpl.h"

#include "JoltPhysicsBackend.h"
#include "JoltRegistration.h"
#include "JoltConversions.h"

#include <limits>
#include <Jolt/Physics/Collision/CastResult.h>

namespace rei::physics::internal
{
    JoltPhysicsBackend::JoltPhysicsBackend(const PhysicsSettings& settings) :
        _objectLayerCount(settings.ObjectLayerCount),
        _broadPhaseLayers(_objectLayerCount, BROAD_PHASE_LAYER_COUNT),
        _layerPairs(_objectLayerCount)
    {
        for (u32 first = 0; first < _objectLayerCount; ++first)
            for (u32 second = first; second < _objectLayerCount; ++second)
                _layerPairs.EnableCollision(static_cast<JPH::ObjectLayer>(first), static_cast<JPH::ObjectLayer>(second));

        // The table maps every object layer to broad-phase layer 0 by default.
        _world.Init(settings.MaxBodies, 0, settings.MaxBodies, settings.MaxBodies,
            _broadPhaseLayers, _broadPhaseFilter, _layerPairs);
        _world.SetGravity(ToJoltVector(settings.Gravity));
        _world.SetContactListener(&_collisionListener);
    }

    bool JoltPhysicsBackend::Step(const f32 deltaSeconds)
    {
        ApplyScheduledLoads(deltaSeconds);

        const auto result = _world.Update(deltaSeconds, 1, &_tempStorage, &_jobs);
        auto collisions = _collisionListener.TakePairs();
        if (result == JPH::EPhysicsUpdateError::None)
        {
            RetainSleepingCollisions(collisions);
            UpdatePairs(_collisionPairs, collisions, ColliderEventKind::Collision);
            _movedBodies.clear();
            if (!_triggers.empty() || !_triggerPairs.empty()) CollectTriggerEvents();
            return true;
        }
        LOG_ERROR("Jolt physics step failed ({})", static_cast<u32>(result))
        return false;
    }

    std::optional<RaycastHit> JoltPhysicsBackend::Raycast(const math::Ray& ray, const f32 maxDistance) const
    {
        const auto joltRay = ToJoltRay(ray, maxDistance);
        JPH::RayCastResult hit;
        if (!_world.GetNarrowPhaseQuery().CastRay(joltRay, hit)) return std::nullopt;

        const BodyHandle body{_world.GetBodyInterface().GetUserData(hit.mBodyID)};
        if (body.BodyId == 0) return std::nullopt;

        return RaycastHit{
            .Body = body,
            .Position = FromJoltPosition(joltRay.GetPointOnRay(hit.mFraction)),
            .Distance = hit.mFraction * maxDistance
        };
    }

    std::unique_ptr<IPhysicsBackend> CreateJoltPhysicsBackend(const PhysicsSettings& settings)
    {
        REI_THROW_IF(settings.MaxBodies == 0 || settings.MaxBodies > JPH::PhysicsSystem::cMaxBodiesLimit,
            "MaxBodies is outside the supported Jolt range")
        REI_THROW_IF(settings.ObjectLayerCount == 0 || settings.ObjectLayerCount > std::numeric_limits<u8>::max() + 1u,
            "ObjectLayerCount is outside the range supported by body layers")

        InitializeJolt();
        return std::make_unique<JoltPhysicsBackend>(settings);
    }
}
