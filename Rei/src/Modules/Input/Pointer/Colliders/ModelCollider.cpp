#include "pch.h"
#include "ModelCollider.h"

namespace rei::physics
{
    ColliderType ModelCollider::GetType() const
    {
        return Model;
    }

    bool ModelCollider::IsAvailable() const
    {
        return _model.IsLoaded();
    }

    void ModelCollider::SetModel(const assets::AssetRef<render::Model>& model)
    {
        _model = model;
    }

    bool ModelCollider::Intersect(const math::Ray& ray, const glm::mat4& model, math::Vector3& out_intersectionPoint) const
    {
        const auto* asset = _model.Get();
        if (asset == nullptr) return false;
        const auto& meshes = asset->GetMeshes();
        if (meshes.empty()) return false;

        math::Ray localRay;
        f32 determinantScale;
        if (!render::MeshBVHNode::TryMakeLocalRay(ray, model, localRay, determinantScale)) return false;

        math::Vector3 localPoint;
        for (const auto& mesh : meshes)
        {
            if (!mesh.BVHRoot.IsLocalRayIntersecting(mesh, localRay, determinantScale, localPoint)) continue;
            out_intersectionPoint = localPoint.Transform(model);
            return true;
        }
        return false;
    }
}
