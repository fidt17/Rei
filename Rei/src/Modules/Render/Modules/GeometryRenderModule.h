#pragma once
#include "Common/Profiling/GpuTimer.h"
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
    class LightingRenderModule;
    class Material;
    class Model;
    class Shader;

    class GeometryRenderModule
    {
    public:
        GeometryRenderModule(const CameraModule& camera, const LightingRenderModule& lighting);

        void Render(i32 minSortingOrder, i32 maxSortingOrder) const;
        void RenderWithOverrideMaterial(const assets::AssetRef<Material>& material) const;
        void Dispose();

    private:
        template <typename TRenderer>
        void RenderComponents(i32 minSortingOrder, i32 maxSortingOrder) const;
        void RenderMeshesWithOverrideMaterial(const assets::AssetRef<Material>& material) const;
        void RenderSpritesWithOverrideMaterial(const assets::AssetRef<Material>& material) const;
        void SetObjectShaderData(const Shader& shader, const Transform& transform, const assets::AssetRef<Model>& model, ecs::Entity entity) const;

        const CameraModule& _camera;
        const LightingRenderModule& _lighting;
        mutable profiling::GpuTimer _gpuGeometry{profiling::markers::GPU_GEOMETRY_NS.Id, profiling::markers::GPU_GEOMETRY_SAMPLES.Id};
    };
}
