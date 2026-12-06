#include "pch.h"
#include "GeometryRenderModule.h"
#include "Common/Profiling/ProfileMarkers.h"

#include "CameraModule.h"
#include "Lighting/LightingRenderModule.h"
#include "Ecs/Ecs.h"
#include "Ecs/World.h"
#include "Engine/Services.h"
#include "Modules/Components/ActiveTag.h"
#include "Modules/Render/FrameModelMatrices.h"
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

    GeometryRenderModule::GeometryRenderModule(const CameraModule& camera, const LightingRenderModule& lighting, FrameModelMatrices& modelMatrices)
        : _camera(camera), _lighting(lighting), _modelMatrices(modelMatrices)
    {
    }

    void GeometryRenderModule::Render(const i32 minSortingOrder, const i32 maxSortingOrder) const
    {
        ModelUniformLocations modelLocations;
        RenderComponents<MeshRenderer>(minSortingOrder, maxSortingOrder, modelLocations);
        RenderComponents<SpriteRenderer>(minSortingOrder, maxSortingOrder, modelLocations);
    }

    void GeometryRenderModule::RenderWithOverrideMaterial(const assets::AssetRef<Material>& material) const
    {
        REI_PROFILE_SCOPE(profiling::markers::DEPTH_PREVIEW_GEOMETRY.Id);
        if (!material.IsLoaded()) return;

        ModelUniformLocations modelLocations;
        RenderMeshesWithOverrideMaterial(material, modelLocations);
        RenderSpritesWithOverrideMaterial(material, modelLocations);
    }

    template <typename TRenderer>
    void GeometryRenderModule::RenderComponents(const i32 minSortingOrder, const i32 maxSortingOrder, ModelUniformLocations& modelLocations) const
    {
        ForEachEnabledRenderer<TRenderer>([&](TRenderer& renderer, const ecs::Entity entity)
        {
            const auto& material = renderer.GetRenderMaterial();
            const auto sortingOrder = material.GetSortingOrder();
            if (sortingOrder < minSortingOrder || sortingOrder > maxSortingOrder) return;

            SetObjectShaderData(material.GetShader(), renderer.GetTransform(), renderer.GetModel(), entity, modelLocations);
            if constexpr (std::is_same_v<TRenderer, MeshRenderer>) renderer.Render(material);
            else renderer.Render();
        });
    }

    void GeometryRenderModule::RenderMeshesWithOverrideMaterial(const assets::AssetRef<Material>& material, ModelUniformLocations& modelLocations) const
    {
        ForEachEnabledRenderer<MeshRenderer>([&](MeshRenderer& renderer, const ecs::Entity entity)
        {
            if (!renderer.GetModel().IsLoaded()) return;
            SetObjectShaderData(material->GetShader(), renderer.GetTransform(), renderer.GetModel(), entity, modelLocations);
            renderer.Render(*material.Get());
        });
    }

    void GeometryRenderModule::RenderSpritesWithOverrideMaterial(const assets::AssetRef<Material>& material, ModelUniformLocations& modelLocations) const
    {
        ForEachEnabledRenderer<SpriteRenderer>([&](const SpriteRenderer& renderer, const ecs::Entity entity)
        {
            const auto& model = renderer.GetModel();
            if (!model.IsLoaded()) return;

            SetObjectShaderData(material->GetShader(), renderer.GetTransform(), model, entity, modelLocations);
            material->Use();
            for (const auto& mesh : model->GetMeshes())
            {
                mesh.Render();
            }
        });
    }

    void GeometryRenderModule::SetObjectShaderData(const Shader& shader, const Transform& transform, const assets::AssetRef<Model>& model,
        const ecs::Entity entity, ModelUniformLocations& modelLocations) const
    {
        const auto modelMatrix = _modelMatrices.Get(transform);
        _lighting.SetLightValues(shader, model.IsLoaded() ? model->GetBounds() : math::Bounds{}, modelMatrix, entity);

        REI_PROFILE_SCOPE(profiling::markers::OBJECT_DATA.Id);
        const auto [location, firstUse] = modelLocations.try_emplace(shader.GetProgramRevision(), -1);
        if (firstUse)
        {
            location->second = shader.GetLocation("_Model");
            shader.SetViewMatrices(_camera.GetProjectionMatrix(), _camera.GetViewMatrix(), modelMatrix);
            return;
        }

        const Shader::UniformBatch uniforms(shader);
        const profiling::UniformPhaseScope phase(profiling::UniformPhase::Object);
        shader.SetMatrix4f(location->second, modelMatrix);
    }
}
