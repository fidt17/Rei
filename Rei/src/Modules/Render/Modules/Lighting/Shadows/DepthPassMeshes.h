#pragma once

#include "Engine/Engine.h"
#include "Modules/Components/ActiveTag.h"
#include "Modules/Render/RenderTransform.h"
#include "rei_behaviours/render/MeshRenderer.h"

namespace rei::render
{
    template<typename SetModelMatrix>
    void DrawDepthPassMeshes(SetModelMatrix setModelMatrix)
    {
        ECS_WORLD(GetInternalWorld());
        const auto renderers = FILTER(MeshRenderer, ActiveTag);
        FOR(e, renderers)
        {
            auto& renderer = GET(e, MeshRenderer);
            auto& model = renderer.GetModel();
            if (!renderer.IsEnabled() || !model.IsLoaded() || !renderer.GetRenderMaterial().UseDepth()) continue;

            setModelMatrix(GetRenderModelMatrix(renderer.GetTransform()));
            for (const auto& mesh : model->GetMeshes()) mesh.Render();
        }
    }
}
