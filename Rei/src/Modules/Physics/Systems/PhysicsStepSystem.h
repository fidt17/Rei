#pragma once

#include <span>

#include "Common/Primitives.h"
#include "Ecs/System.h"

namespace rei::physics
{
    namespace internal { class PhysicsSimulation; }

    class PhysicsStepSystem final : public ecs::System
    {
    public:
        explicit PhysicsStepSystem(const std::shared_ptr<ecs::World>& world);

        void OnUpdate() override;
        f32 Advance(internal::PhysicsSimulation& physics, f64 frameSeconds);

    private:
        void RunFixedUpdates(std::span<const ecs::Entity> activeEntities, f32 stepSeconds);

        std::shared_ptr<ecs::Filter> _activeBehaviours;
        f64 _fractionalSteps = 0.0;
    };
}
