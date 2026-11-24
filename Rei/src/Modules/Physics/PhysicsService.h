#pragma once

#include <memory>

namespace rei::physics
{
    namespace internal { class IPhysicsBackend; }

    class PhysicsService
    {
    public:
        PhysicsService();
        explicit PhysicsService(std::unique_ptr<internal::IPhysicsBackend> backend);
        ~PhysicsService();

    private:
        std::unique_ptr<internal::IPhysicsBackend> _backend;
    };
}
