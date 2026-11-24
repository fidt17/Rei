#pragma once

#include <memory>

#include "PhysicsSettings.h"

namespace rei::physics
{
    namespace internal { class IPhysicsBackend; }

    class PhysicsService
    {
    public:
        explicit PhysicsService(const PhysicsSettings& settings = {});
        explicit PhysicsService(std::unique_ptr<internal::IPhysicsBackend> backend);
        ~PhysicsService();

    private:
        std::unique_ptr<internal::IPhysicsBackend> _backend;
    };
}
