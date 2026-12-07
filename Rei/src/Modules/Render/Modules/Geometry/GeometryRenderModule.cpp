#include "pch.h"
#include "GeometryRenderModule.h"

#include "Common/Profiling/ProfileMarkers.h"
#include "Ecs/Ecs.h"
#include "Ecs/World.h"
#include "Engine/Services.h"
#include "GeometryDrawState.h"
#include "Modules/Components/ActiveTag.h"
#include "Modules/Render/FrameModelMatrices.h"
#include "rei_behaviours/render/MeshRenderer.h"
#include "rei_behaviours/render/SpriteRenderer.h"
#include <type_traits>

namespace rei::render
{
    namespace
    {
        template <typename TRenderer, typename TDraw>
        void ForEachEnabledRenderer(TDraw draw)
        {
            ECS_WORLD(GetInternalWorld());
            const auto renderers = FILTER(TRenderer, ActiveTag);
            FOR(entity, renderers)
            {
                auto& renderer = GET(entity, TRenderer);
                if (renderer.IsEnabled()) draw(renderer, entity);
            }
        }
    }

    GeometryRenderModule::GeometryRenderModule(const CameraModule& camera, const LightingRenderModule& lighting, FrameModelMatrices& modelMatrices)
        : _camera(camera), _lighting(lighting), _modelMatrices(modelMatrices), _meshPass(lighting)
    {
    }

    void GeometryRenderModule::RenderScene(const std::span<const FrameMesh> meshes, const i32 minSortingOrder, const i32 maxSortingOrder)
    {
        const GeometrySortingRange range{minSortingOrder, maxSortingOrder};
        GeometryDrawState drawState(_camera, _lighting);
        _meshPass.Render(meshes, range, drawState);
        RenderComponents<SpriteRenderer>(range, drawState);
    }

    void GeometryRenderModule::RenderSceneWithOverrideMaterial(const std::span<const FrameMesh> meshes,
        const Material& material, const i32 minSortingOrder, const i32 maxSortingOrder) const
    {
        const GeometrySortingRange range{minSortingOrder, maxSortingOrder};
        GeometryDrawState drawState(_camera, _lighting);
        _meshPass.RenderWithOverrideMaterial(meshes, material, range, drawState);
        RenderComponents<SpriteRenderer>(range, drawState);
    }

    void GeometryRenderModule::Render(const i32 minSortingOrder, const i32 maxSortingOrder) const
    {
        const GeometrySortingRange range{minSortingOrder, maxSortingOrder};
        GeometryDrawState drawState(_camera, _lighting);
        RenderComponents<MeshRenderer>(range, drawState);
        RenderComponents<SpriteRenderer>(range, drawState);
    }

    void GeometryRenderModule::RenderWithOverrideMaterial(const assets::AssetRef<Material>& material) const
    {
        REI_PROFILE_SCOPE(profiling::markers::DEPTH_PREVIEW_GEOMETRY.Id);
        if (!material.IsLoaded()) return;

        GeometryDrawState drawState(_camera, _lighting);
        RenderComponentsWithOverrideMaterial<MeshRenderer>(*material.Get(), drawState);
        RenderComponentsWithOverrideMaterial<SpriteRenderer>(*material.Get(), drawState);
    }

    template <typename TRenderer>
    void GeometryRenderModule::RenderComponents(const GeometrySortingRange range, GeometryDrawState& drawState) const
    {
        ForEachEnabledRenderer<TRenderer>([&](TRenderer& renderer, const ecs::Entity entity)
        {
            const auto& material = renderer.GetRenderMaterial();
            if (!range.Contains(material.GetSortingOrder())) return;

            const auto* model = renderer.GetModel().Get();
            const auto& matrix = _modelMatrices.Get(renderer.GetTransform());
            drawState.ApplyObject(material.GetShader(), matrix, model != nullptr ? model->GetBounds() : math::Bounds{}, entity);
            if constexpr (std::is_same_v<TRenderer, MeshRenderer>) renderer.Render(material);
            else renderer.Render();
        });
    }

    template <typename TRenderer>
    void GeometryRenderModule::RenderComponentsWithOverrideMaterial(const Material& material, GeometryDrawState& drawState) const
    {
        ForEachEnabledRenderer<TRenderer>([&](TRenderer& renderer, const ecs::Entity entity)
        {
            const auto& model = renderer.GetModel();
            if (!model.IsLoaded()) return;

            drawState.ApplyObject(material.GetShader(), _modelMatrices.Get(renderer.GetTransform()), model->GetBounds(), entity);
            if constexpr (std::is_same_v<TRenderer, MeshRenderer>)
            {
                renderer.Render(material);
            }
            else
            {
                material.Use();
                for (const auto& mesh : model->GetMeshes()) mesh.Render();
            }
        });
    }
}
