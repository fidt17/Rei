#pragma once

#include "Modules/Behaviour/Behaviour.h"
#include "Modules/Physics/Bodies/BodyMotion.h"

namespace rei::physics
{
    class PhysicsBody : public Behaviour
    {
        REQUIRE_COMPONENT(Transform)
        BEHAVIOUR_BODY(PhysicsBody)

        SERIALIZE BodyMotion _motion = BodyMotion::Dynamic;

    public:
        REI_API BodyMotion GetMotion() const { return _motion; }
    };
}

EXPORT_COMPONENT(rei::physics::PhysicsBody)
