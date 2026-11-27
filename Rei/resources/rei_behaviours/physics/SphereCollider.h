#pragma once

#include "Collider.h"

namespace rei::physics
{
    class SphereCollider final : public Collider
    {
        REQUIRE_COMPONENT(Transform)
        BEHAVIOUR_BODY_WITH_BASE(SphereCollider, Collider)

        SERIALIZE f32 _radius = 0.5f;
        SERIALIZE math::Vector3 _center = math::Vector3(0.0f, 0.0f, 0.0f);

    public:
        f32 GetRadius() const { return _radius; }
        const math::Vector3& GetCenter() const { return _center; }
        REI_API bool SetBounds(const math::Vector3& center, f32 radius);
        REI_API ColliderShape GetBodyShape(const math::Vector3& scale) const override;
        REI_API void OnGizmosSelected() override;
    };
}

EXPORT_COMPONENT(rei::physics::SphereCollider)
