#include "pch.h"
#include "ShadowCasterList.h"

#include "Common/Profiling/ProfileMarkers.h"
#include "Modules/Render/FrameMeshCollector.h"
#include "Modules/Render/Material/Material.h"
#include "Modules/Render/Model/Model.h"

namespace rei::render
{
    std::span<const ShadowCaster> ShadowCasterList::Collect(const std::span<const FrameMesh> meshes)
    {
        REI_PROFILE_SCOPE(profiling::markers::SHADOW_COLLECT_CASTERS.Id);
        Clear();
        for (const auto& mesh : meshes)
        {
            if (!mesh.DrawMaterial.UseDepth()) continue;
            auto& caster = _casters.emplace_back(mesh.ModelAsset.GetMeshes(), mesh.ModelMatrix, mesh.ModelAsset.GetBounds());
            if (mesh.DrawMaterial.GetShader().GetBlendMode() == ShaderBlendMode::Cutout) caster.CutoutMaterial = mesh.DrawMaterial;
        }
        profiling::Count(profiling::markers::SHADOW_CASTERS.Id, _casters.size());
        return _casters;
    }
}
