#include "pch.h"
#include "FrameMeshCollector.h"

#include "Common/Profiling/ProfileMarkers.h"
#include "Ecs/Ecs.h"
#include "Ecs/World.h"
#include "Engine/Services.h"
#include "FrameModelMatrices.h"
#include "Modules/Components/ActiveTag.h"
#include "rei_behaviours/render/MeshRenderer.h"

std::span<const rei::render::FrameMesh> rei::render::FrameMeshCollector::Collect(FrameModelMatrices& matrices)
{
    REI_PROFILE_SCOPE(profiling::markers::FRAME_MESH_COLLECT.Id);
    Clear();
    ECS_WORLD(GetInternalWorld());
    const auto renderers = FILTER(MeshRenderer, ActiveTag);
    u64 visited = 0;
    FOR(entity, renderers)
    {
        ++visited;
        auto& renderer = GET(entity, MeshRenderer);
        if (!renderer.IsEnabled()) continue;
        const auto* model = renderer.GetModel().Get();
        if (model == nullptr || model->GetMeshes().empty()) continue;

        _meshes.push_back({entity, *model, renderer.GetRenderMaterial(), matrices.Get(renderer.GetTransform())});
    }
    profiling::Count(profiling::markers::FRAME_MESH_VISITED.Id, visited);
    profiling::Count(profiling::markers::FRAME_MESH_COLLECTED.Id, _meshes.size());
    return _meshes;
}
