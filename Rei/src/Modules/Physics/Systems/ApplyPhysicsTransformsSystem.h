#pragma once

#include "Ecs/System.h"

namespace rei::physics
{
    class PhysicsSyncContext;

    class ApplyPhysicsTransformsSystem final : public ecs::System
    {
    public:
        ApplyPhysicsTransformsSystem(const std::shared_ptr<ecs::World>& world, const std::shared_ptr<PhysicsSyncContext>& context);
        void OnUpdate() override;

    private:
        std::shared_ptr<PhysicsSyncContext> _context;
    };
}
