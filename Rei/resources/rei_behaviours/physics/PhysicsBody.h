#pragma once

#include <cmath>

#include "Modules/Behaviour/Behaviour.h"
#include "Modules/Physics/Bodies/BodyMotion.h"

namespace rei::physics
{
    class PhysicsBody : public Behaviour
    {
        REQUIRE_COMPONENT(Transform)
        BEHAVIOUR_BODY(PhysicsBody)

        SERIALIZE BodyMotion _motion = BodyMotion::Dynamic;
        SERIALIZE f32 _mass = 1.0f;

    public:
        REI_API BodyMotion GetMotion() const { return _motion; }
        REI_API f32 GetMass() const { return _mass; }

        void AfterREI_SET() override
        {
            if (!std::isnormal(_mass) || _mass <= 0.0f) _mass = 1.0f;
        }
    };
}

EXPORT_COMPONENT(rei::physics::PhysicsBody)
