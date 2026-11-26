#pragma once
#include "PointerCollider.h"

namespace rei::physics
{
    class PointerSphereCollider : public PointerCollider
    {
    private:
        SERIALIZABLE_BODY(PointerSphereCollider)

        SERIALIZE f32 _radius = 1;

    public:
        REI_API ColliderType GetType() const override;

        REI_API f32 GetRadius() const;
        REI_API void SetRadius(f32 radius);

        REI_API bool Intersect(const math::Ray& ray, const glm::mat4& model, math::Vector3& out_intersectionPoint) const override;
    };
}
