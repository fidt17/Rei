#include "pch.h"
#include "PhysicsSimulation.h"
#include "PhysicsValidation.h"

#include <cmath>
#include <utility>

#include "Backend/IPhysicsBackend.h"
#include "Backend/Jolt/JoltPhysicsBackend.h"
#include "Common/Profiling/ProfileMarkers.h"
#include "Engine/Services.h"

namespace rei::physics::internal
{
    PhysicsSimulation::PhysicsSimulation(const PhysicsSettings& settings) :
        _settings(settings), _backend(CreateJoltPhysicsBackend(settings))
    {
    }

    PhysicsSimulation::PhysicsSimulation(std::unique_ptr<IPhysicsBackend> backend) : _backend(std::move(backend))
    {
    }

    PhysicsSimulation::~PhysicsSimulation() = default;

    PhysicsSimulation& GetPhysicsSimulation()
    {
        return Services::GetInstance()->GetPhysicsSimulation();
    }

    const PhysicsSimulation* TryGetPhysicsSimulation()
    {
        return Services::GetInstance()->TryGetPhysicsSimulation();
    }

    bool PhysicsSimulation::Configure(const PhysicsSettings& settings, const std::string_view rules)
    {
        if (_nextBodyId != 1 || !IsFinite(settings.Gravity) || settings.StepsPerSecond == 0 ||
            settings.StepsPerSecond > 1000 || settings.MaxStepsPerFrame == 0 || settings.MaxStepsPerFrame > 128 ||
            settings.MaxBodies == 0 || settings.MaxBodies > PhysicsSettings::MAX_PROJECT_BODIES ||
            settings.ObjectLayerCount < 32 || settings.ObjectLayerCount > 256) return false;

        auto backend = CreateJoltPhysicsBackend(settings);
        CollisionLayerConfiguration layers;
        if (!layers.Configure(rules, *backend)) return false;
        _backend = std::move(backend);
        _collisionLayers = std::move(layers);
        _settings = settings;
        return true;
    }

    bool PhysicsSimulation::ConfigureCollisionLayers(const std::string_view rules)
    {
        return _nextBodyId == 1 && _collisionLayers.Configure(rules, *_backend);
    }

    u8 PhysicsSimulation::ResolveCollisionLayer(const i32 id) const
    {
        return _collisionLayers.Resolve(id);
    }

    std::vector<ColliderEvent> PhysicsSimulation::DrainColliderEvents()
    {
        return _backend->DrainColliderEvents();
    }

    void PhysicsSimulation::SetBodyInterpolation(const ecs::Entity entity, const BodyHandle body, const bool enabled)
    {
        auto& interpolation = _syncContext.GetPoseInterpolation();
        if (!enabled)
        {
            if (!interpolation.Empty()) interpolation.Untrack(entity);
            return;
        }
        if (interpolation.Tracks(entity, body)) return;
        if (const auto pose = GetBodyTransform(body)) interpolation.Track(entity, body, *pose);
    }

    bool PhysicsSimulation::Step(const f32 deltaSeconds)
    {
        return StepFixed(deltaSeconds, 1);
    }

    bool PhysicsSimulation::StepFixed(const f32 stepSeconds, const u32 steps, const std::function<void(f32)>& beforeStep)
    {
        const auto span = stepSeconds * static_cast<f32>(steps);
        if (!std::isfinite(span) || span <= 0.0f) return false;

        bool succeeded = true;
        for (u32 step = 0; step < steps; ++step)
        {
            if (beforeStep) beforeStep(stepSeconds);
            bool advanced;
            {
                REI_PROFILE_SCOPE(profiling::markers::PHYSICS_STEP.Id);
                if (step == 0) _backend->PrepareKinematicMotion(span);
                advanced = _backend->Step(stepSeconds);
            }
            REI_PROFILE_SCOPE(profiling::markers::PHYSICS_RECORD_POSES.Id);
            _syncContext.GetPoseInterpolation().RecordStep(
                [&](const BodyHandle body) { return _backend->GetBodyTransform(body); }, advanced);
            succeeded &= advanced;
        }
        return succeeded;
    }
}
