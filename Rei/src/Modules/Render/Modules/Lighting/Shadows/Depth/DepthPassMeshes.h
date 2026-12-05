#pragma once

#include "Engine/Engine.h"
#include "Modules/Components/ActiveTag.h"
#include "rei_behaviours/render/MeshRenderer.h"

namespace rei::render
{
    template<typename SetTransform>
    void DrawDepthPassMeshes(SetTransform setTransform)
    {
        ECS_WORLD(GetInternalWorld());
        const auto renderers = FILTER(MeshRenderer, ActiveTag);
        FOR(e, renderers)
        {
            auto& renderer = GET(e, MeshRenderer);
            auto& model = renderer.GetModel();
            if (!renderer.IsEnabled() || !model.IsLoaded() || !renderer.GetRenderMaterial().UseDepth()) continue;

            setTransform(renderer.GetTransform());
            for (const auto& mesh : model->GetMeshes()) mesh.Render();
        }
    }
}
