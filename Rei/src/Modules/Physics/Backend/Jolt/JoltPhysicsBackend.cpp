#include "pch.h"
#include "JoltPhysicsBackendImpl.h"

#include "JoltPhysicsBackend.h"
#include "JoltRegistration.h"
#include "JoltConversions.h"
#include "Common/Profiling/ProfileMarkers.h"

#include <limits>

namespace rei::physics::internal
{
    JoltPhysicsBackend::JoltPhysicsBackend(const PhysicsSettings& settings) :
        _objectLayerCount(settings.ObjectLayerCount),
        _broadPhaseLayers(_objectLayerCount + 1, BROAD_PHASE_LAYER_COUNT),
        _layerPairs(_objectLayerCount + 1),
        _simShapeFilter(_layerPairs)
    {
        // The extra object layer lets compound bodies reach per-shape filtering.
        for (u32 first = 0; first <= _objectLayerCount; ++first)
            for (u32 second = first; second <= _objectLayerCount; ++second)
                _layerPairs.EnableCollision(static_cast<JPH::ObjectLayer>(first), static_cast<JPH::ObjectLayer>(second));

        // The table maps every object layer to broad-phase layer 0 by default.
        _world.Init(settings.MaxBodies, 0, settings.MaxBodies, settings.MaxBodies,
            _broadPhaseLayers, _broadPhaseFilter, _layerPairs);
        _world.SetGravity(ToJoltVector(settings.Gravity));
        _world.SetContactListener(&_collisionListener);
        _world.SetSimShapeFilter(&_simShapeFilter);
    }

    bool JoltPhysicsBackend::Step(const f32 deltaSeconds)
    {
        {
            REI_PROFILE_SCOPE(profiling::markers::PHYSICS_LOADS.Id);
            ApplyScheduledLoads(deltaSeconds);
        }

        if (auto* profiler = profiling::ProfilingService::Current())
        {
            profiler->AddCounter(profiling::markers::PHYSICS_BODIES.Id, _world.GetNumBodies());
            profiler->AddCounter(profiling::markers::PHYSICS_ACTIVE_BODIES.Id, _world.GetNumActiveBodies(JPH::EBodyType::RigidBody));
        }

        JPH::EPhysicsUpdateError result;
        {
            REI_PROFILE_SCOPE(profiling::markers::PHYSICS_SIMULATE.Id);
            result = _world.Update(deltaSeconds, 1, &_tempStorage, &_jobs);
        }
        auto collisions = _collisionListener.TakePairs();
        if (result == JPH::EPhysicsUpdateError::None)
        {
            {
                REI_PROFILE_SCOPE(profiling::markers::PHYSICS_CONTACTS.Id);
                RetainSleepingCollisions(collisions);
                UpdatePairs(_collisionPairs, collisions, ColliderEventKind::Collision);
                _movedBodies.clear();
            }
            if (!_triggers.empty() || !_triggerPairs.empty())
            {
                REI_PROFILE_SCOPE(profiling::markers::PHYSICS_TRIGGERS.Id);
                CollectTriggerEvents();
            }
            return true;
        }
        LOG_ERROR("Jolt physics step failed ({})", static_cast<u32>(result))
        return false;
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
