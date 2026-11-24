#pragma once

#include <memory>

#include "Modules/Physics/PhysicsSettings.h"

namespace rei::physics::internal
{
    class IPhysicsBackend;

    std::unique_ptr<IPhysicsBackend> CreateJoltPhysicsBackend(const PhysicsSettings& settings);
}
