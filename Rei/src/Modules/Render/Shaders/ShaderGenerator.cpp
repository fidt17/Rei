#include "pch.h"
#include "ShaderGenerator.h"
#include "rei_data_assets/render/RendererSettings.h"

#include "Modules/Assets/Core/AssetIds.h"
#include "Modules/Assets/Types/TextAsset.h"
#include <string_view>
#include <vector>

namespace rei::render
{
    namespace
    {
        bool ExtractMeshInstancingPragma(std::string& content)
        {
            constexpr std::string_view pragma = "#pragma rei mesh_instancing";
            const auto first = content.find_first_not_of(" \t\r\n");
            if (first == std::string::npos) return false;

            auto line = std::string_view(content).substr(first);
            line = line.substr(0, line.find('\n'));
            line = line.substr(0, line.find_last_not_of(" \t\r") + 1);
            if (line != pragma) return false;

            content.erase(first, line.size());
            return true;
        }

        std::string BuildIncludeBlock(const std::string& blockName, const std::vector<std::string>& includeAssetIds)
        {
            std::string block = "\n// --- SHADER " + blockName + " INCLUDES START ---\n";

            for (const auto& includeAssetId : includeAssetIds)
            {
                const auto includeAsset = GetAssetManager().GetById<assets::TextAsset>(includeAssetId);
                block += "\n" + includeAsset->GetValue();
            }

            block += "\n// --- SHADER " + blockName + " INCLUDES END ---\n";
            return block;
        }
    }

    ShaderGenerator& ShaderGenerator::GetInstance()
    {
        static ShaderGenerator instance;
        return instance;
    }

    void ShaderGenerator::Initialize()
    {
        _isInitialized = false;

        _commonIncludes = BuildIncludeBlock("COMMON",
        {
            REI_SHADER_INCLUDE_AMBIENT_LIGHT_ASSET_ID,
            REI_SHADER_INCLUDE_LIGHTING_ASSET_ID,
            REI_SHADER_INCLUDE_SHADER_COMMON_ASSET_ID
        });
        _commonIncludes = "\n#define NR_POINT_LIGHTS " + STRING(REI_MAX_POINT_LIGHTS_COUNT) + "\n#define NR_SPOT_LIGHTS " + STRING(REI_MAX_SPOT_LIGHTS_COUNT)
            + "\n#define NR_SPOT_SHADOWS " + std::to_string(RendererSettings::MAX_SPOT_SHADOW_CASTERS)
            + "\n#define NR_DIRECTIONAL_CASCADES " + std::to_string(RendererSettings::MAX_DIRECTIONAL_SHADOW_CASCADES) + "\n" + _commonIncludes;

        _vertexIncludes = BuildIncludeBlock("VERTEX", {REI_SHADER_INCLUDE_VERTEX_COMMON_ASSET_ID});
        _fragmentIncludes = BuildIncludeBlock("FRAGMENT", {REI_SHADER_INCLUDE_FRAGMENT_COMMON_ASSET_ID});
        _isInitialized = true;
    }

    ShaderGenerator::Sources ShaderGenerator::ComposeSources(std::string content) const
    {
        constexpr std::string_view utf8Bom = "\xEF\xBB\xBF";
        if (content.starts_with(utf8Bom)) content.erase(0, utf8Bom.size());

        const bool meshInstancing = ExtractMeshInstancingPragma(content);
        return {ComposeVertexSource(content), ComposeFragmentSource(content),
            meshInstancing ? ComposeVertexSource(content, true) : std::string{}};
    }

    std::string ShaderGenerator::ComposeVertexSource(const std::string& content) const
    {
        return ComposeVertexSource(content, false);
    }

    std::string ShaderGenerator::ComposeVertexSource(const std::string& content, const bool meshInstanced) const
    {
        REI_THROW_IF(!_isInitialized, "ShaderGenerator is not initialized");
        std::string header = "#version 330 core\n";
        if (meshInstanced) header += "#define REI_MESH_INSTANCING\n";
        return header + _commonIncludes + _vertexIncludes + "\n#define VERTEX;\n" + content;
    }

    std::string ShaderGenerator::ComposeFragmentSource(const std::string& content) const
    {
        REI_THROW_IF(!_isInitialized, "ShaderGenerator is not initialized");
        return "#version 330 core\n" + _commonIncludes + _fragmentIncludes + "\n#define FRAGMENT;\n" + content;
    }
}
