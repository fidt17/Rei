#pragma once
#include "Ecs/Entity.h"
#include <unordered_map>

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
        using ModelUniformLocations = std::unordered_map<u64, i32>;

        template <typename TRenderer>
        void RenderComponents(i32 minSortingOrder, i32 maxSortingOrder, ModelUniformLocations& modelLocations) const;
        void RenderMeshesWithOverrideMaterial(const assets::AssetRef<Material>& material, ModelUniformLocations& modelLocations) const;
        void RenderSpritesWithOverrideMaterial(const assets::AssetRef<Material>& material, ModelUniformLocations& modelLocations) const;
        void SetObjectShaderData(const Shader& shader, const Transform& transform, const assets::AssetRef<Model>& model,
            ecs::Entity entity, ModelUniformLocations& modelLocations) const;

        const CameraModule& _camera;
        const LightingRenderModule& _lighting;
        FrameModelMatrices& _modelMatrices;
    };
}
