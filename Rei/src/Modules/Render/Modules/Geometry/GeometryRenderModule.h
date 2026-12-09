#pragma once
#include "GeometryMeshPass.h"
#include "Modules/Render/FrameMeshCollector.h"
#include <span>
#include <vector>

namespace rei::assets
{
    template <typename T> struct AssetRef;
}

namespace rei::render
{
    class CameraModule;
    class FrameModelMatrices;
    class GeometryDrawState;
    class LightingRenderModule;
    class Material;

    class GeometryRenderModule
    {
    public:
        GeometryRenderModule(const CameraModule& camera, const LightingRenderModule& lighting, FrameModelMatrices& modelMatrices);

        void RenderScene(std::span<const FrameMesh> meshes, i32 minSortingOrder, i32 maxSortingOrder, bool lightingOnly = false);
        void RenderSceneWithOverrideMaterial(std::span<const FrameMesh> meshes, const Material& material, i32 minSortingOrder, i32 maxSortingOrder) const;
        void Render(i32 minSortingOrder, i32 maxSortingOrder) const;
        void RenderWithOverrideMaterial(const assets::AssetRef<Material>& material) const;

    private:
        void CollectVisibleMeshes(std::span<const FrameMesh> meshes, GeometrySortingRange range);

        template <typename TRenderer>
        void RenderComponents(GeometrySortingRange range, GeometryDrawState& drawState) const;
        template <typename TRenderer>
        void RenderComponentsWithOverrideMaterial(const Material& material, GeometryDrawState& drawState) const;

        const CameraModule& _camera;
        const LightingRenderModule& _lighting;
        FrameModelMatrices& _modelMatrices;
        GeometryMeshPass _meshPass;
        std::vector<FrameMesh> _visibleMeshes;
    };
}
