#include "pch.h"
#include "PhysicsService.h"

#include <utility>

#include "Backend/IPhysicsBackend.h"

namespace rei::physics
{
    PhysicsService::PhysicsService() = default;

    PhysicsService::PhysicsService(std::unique_ptr<internal::IPhysicsBackend> backend) : _backend(std::move(backend))
    {
    }

    PhysicsService::~PhysicsService() = default;
}
