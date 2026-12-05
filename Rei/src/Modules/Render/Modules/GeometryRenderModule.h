#pragma once
#include "Ecs/Entity.h"

namespace rei
{
    class Transform;
}

namespace rei::assets
{
    template <typename T> struct AssetRef;
}

namespace rei::render
{
    class CameraModule;
    class FrameModelMatrices;
    class LightingRenderModule;
    class Material;
    class Model;
    class Shader;

    class GeometryRenderModule
    {
    public:
        GeometryRenderModule(const CameraModule& camera, const LightingRenderModule& lighting, FrameModelMatrices& modelMatrices);

        void Render(i32 minSortingOrder, i32 maxSortingOrder) const;
        void RenderWithOverrideMaterial(const assets::AssetRef<Material>& material) const;

    private:
        template <typename TRenderer>
        void RenderComponents(i32 minSortingOrder, i32 maxSortingOrder) const;
        void RenderMeshesWithOverrideMaterial(const assets::AssetRef<Material>& material) const;
        void RenderSpritesWithOverrideMaterial(const assets::AssetRef<Material>& material) const;
        void SetObjectShaderData(const Shader& shader, const Transform& transform, const assets::AssetRef<Model>& model, ecs::Entity entity) const;

        const CameraModule& _camera;
        const LightingRenderModule& _lighting;
        FrameModelMatrices& _modelMatrices;
    };
}
