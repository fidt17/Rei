#include "pch.h"
#include "ShadowCasterList.h"

#include "Common/Profiling/ProfileMarkers.h"
#include "Ecs/Ecs.h"
#include "Ecs/World.h"
#include "Engine/Services.h"
#include "Modules/Components/ActiveTag.h"
#include "Modules/Render/FrameModelMatrices.h"
#include "rei_behaviours/render/MeshRenderer.h"

namespace rei::render
{
    std::span<const ShadowCaster> ShadowCasterList::GetOrCollect()
    {
        if (_collected) return _casters;

        REI_PROFILE_SCOPE(profiling::markers::SHADOW_COLLECT_CASTERS.Id);
        ECS_WORLD(GetInternalWorld());
        const auto renderers = FILTER(MeshRenderer, ActiveTag);
        FOR(entity, renderers)
        {
            auto& renderer = GET(entity, MeshRenderer);
            if (!renderer.IsEnabled()) continue;
            const auto* model = renderer.GetModel().Get();
            if (model == nullptr || !renderer.GetRenderMaterial().UseDepth()) continue;

            _casters.push_back({model->GetMeshes(), _modelMatrices.Get(renderer.GetTransform()), model->GetBounds()});
        }
        _collected = true;
        profiling::Count(profiling::markers::SHADOW_CASTERS.Id, _casters.size());
        return _casters;
    }

    void ShadowCasterList::Clear()
    {
        _casters.clear();
        _collected = false;
    }
}
