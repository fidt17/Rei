#include "pch.h"
#include "PhysicsService.h"

#include <utility>

#include "Backend/IPhysicsBackend.h"
#include "Backend/Jolt/JoltPhysicsBackend.h"

namespace rei::physics
{
    PhysicsService::PhysicsService(const PhysicsSettings& settings) : _backend(internal::CreateJoltPhysicsBackend(settings))
    {
    }

    PhysicsService::PhysicsService(std::unique_ptr<internal::IPhysicsBackend> backend) : _backend(std::move(backend))
    {
    }

    PhysicsService::~PhysicsService() = default;
}
