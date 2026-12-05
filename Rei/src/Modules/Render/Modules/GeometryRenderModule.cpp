#include "pch.h"
#include "GeometryRenderModule.h"

#include "CameraModule.h"
#include "LightingRenderModule.h"
#include "Ecs/Ecs.h"
#include "Ecs/World.h"
#include "Engine/Services.h"
#include "Modules/Components/ActiveTag.h"
#include "Modules/Render/RenderTransform.h"
#include "rei_behaviours/render/MeshRenderer.h"
#include "rei_behaviours/render/SpriteRenderer.h"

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

    GeometryRenderModule::GeometryRenderModule(const CameraModule& camera, const LightingRenderModule& lighting)
        : _camera(camera), _lighting(lighting)
    {
    }

    void GeometryRenderModule::Render(const i32 minSortingOrder, const i32 maxSortingOrder) const
    {
        REI_PROFILE_SCOPE(profiling::markers::GEOMETRY.Id);
        profiling::GpuTimer::Scope gpu(_gpuGeometry);
        RenderComponents<MeshRenderer>(minSortingOrder, maxSortingOrder);
        RenderComponents<SpriteRenderer>(minSortingOrder, maxSortingOrder);
    }

    void GeometryRenderModule::RenderWithOverrideMaterial(const assets::AssetRef<Material>& material) const
    {
        REI_PROFILE_SCOPE(profiling::markers::GEOMETRY.Id);
        profiling::GpuTimer::Scope gpu(_gpuGeometry);
        RenderMeshesWithOverrideMaterial(material);
        RenderSpritesWithOverrideMaterial(material);
    }

    void GeometryRenderModule::Dispose()
    {
        _gpuGeometry.Dispose();
    }

    template <typename TRenderer>
    void GeometryRenderModule::RenderComponents(const i32 minSortingOrder, const i32 maxSortingOrder) const
    {
        ForEachEnabledRenderer<TRenderer>([&](TRenderer& renderer, const ecs::Entity entity)
        {
            const auto& material = renderer.GetRenderMaterial();
            const auto sortingOrder = material.GetSortingOrder();
            if (sortingOrder < minSortingOrder || sortingOrder > maxSortingOrder) return;

            SetObjectShaderData(material.GetShader(), renderer.GetTransform(), renderer.GetModel(), entity);
            renderer.Render();
        });
    }

    void GeometryRenderModule::RenderMeshesWithOverrideMaterial(const assets::AssetRef<Material>& material) const
    {
        ForEachEnabledRenderer<MeshRenderer>([&](MeshRenderer& renderer, const ecs::Entity entity)
        {
            const auto originalMaterial = renderer.GetMaterial();
            renderer.SetMaterial(material);
            SetObjectShaderData(renderer.GetRenderMaterial().GetShader(), renderer.GetTransform(), renderer.GetModel(), entity);
            renderer.Render();
            renderer.SetMaterial(originalMaterial);
        });
    }

    void GeometryRenderModule::RenderSpritesWithOverrideMaterial(const assets::AssetRef<Material>& material) const
    {
        ForEachEnabledRenderer<SpriteRenderer>([&](const SpriteRenderer& renderer, const ecs::Entity entity)
        {
            const auto& model = renderer.GetModel();
            if (!model.IsLoaded()) return;

            SetObjectShaderData(material->GetShader(), renderer.GetTransform(), model, entity);
            material->Use();
            for (const auto& mesh : model->GetMeshes())
            {
                mesh.Render();
            }
        });
    }

    void GeometryRenderModule::SetObjectShaderData(const Shader& shader, const Transform& transform, const assets::AssetRef<Model>& model, const ecs::Entity entity) const
    {
        const auto modelMatrix = GetRenderModelMatrix(transform);
        _lighting.SetLightValues(shader, model.IsLoaded() ? model->GetBounds() : math::Bounds{}, modelMatrix, entity);

        REI_PROFILE_SCOPE(profiling::markers::OBJECT_DATA.Id);
        shader.SetViewMatrices(_camera.GetProjectionMatrix(), _camera.GetViewMatrix(), modelMatrix);
    }
}
