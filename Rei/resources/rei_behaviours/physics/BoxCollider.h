#pragma once

#include "Common/Math/Vector3.h"
#include "Collider.h"

namespace rei::physics
{
    class BoxCollider : public Collider
    {
        REQUIRE_COMPONENT(Transform)
        BEHAVIOUR_BODY_WITH_BASE(BoxCollider, Collider)

        SERIALIZE math::Vector3 _size = math::Vector3(1.0f, 1.0f, 1.0f);
        SERIALIZE math::Vector3 _center = math::Vector3(0.0f, 0.0f, 0.0f);

    public:
        REI_API const math::Vector3& GetSize() const;
        REI_API const math::Vector3& GetCenter() const;
        REI_API ColliderShape GetBodyShape(const math::Vector3& scale) const override;
        REI_API bool SetBounds(const math::Vector3& center, const math::Vector3& size);
        REI_API void OnGizmosSelected() override;

    };
}

EXPORT_COMPONENT(rei::physics::BoxCollider)
