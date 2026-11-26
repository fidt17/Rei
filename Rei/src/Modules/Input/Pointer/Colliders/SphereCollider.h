#pragma once
#include "PointerCollider.h"

namespace rei::physics
{
    class SphereCollider : public PointerCollider
    {
    private:
        SERIALIZABLE_BODY(SphereCollider)

        SERIALIZE f32 _radius = 1;

    public:
        REI_API ColliderType GetType() const override;

        REI_API f32 GetRadius() const;
        REI_API void SetRadius(f32 radius);

        REI_API bool Intersect(const math::Ray& ray, const glm::mat4& model, math::Vector3& out_intersectionPoint) const override;
    };
}
