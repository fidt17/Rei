#include "pch.h"
#include "PointerSphereCollider.h"

rei::physics::ColliderType rei::physics::PointerSphereCollider::GetType() const
{
    return Sphere;
}

f32 rei::physics::PointerSphereCollider::GetRadius() const
{
    return _radius;
}

void rei::physics::PointerSphereCollider::SetRadius(const f32 radius)
{
    _radius = radius;
}

bool rei::physics::PointerSphereCollider::Intersect(const math::Ray& ray, const glm::mat4& model, math::Vector3& out_intersectionPoint) const
{
    auto pos = math::Vector3(0, 0, 0);
    pos = pos.Transform(model);

    return SphereRayIntersection(pos, _radius, ray, out_intersectionPoint);
}
