#pragma once

#include "Common/Math/Vector3.h"
#include "Modules/Behaviour/Behaviour.h"

namespace rei::physics
{
    class BoxCollider : public Behaviour
    {
        REQUIRE_COMPONENT(Transform)
        BEHAVIOUR_BODY(BoxCollider)

        SERIALIZE math::Vector3 _size = math::Vector3(1.0f, 1.0f, 1.0f);

    public:
        REI_API const math::Vector3& GetSize() const;
    };
}

EXPORT_COMPONENT(rei::physics::BoxCollider)
