#include "pch.h"
#include "ShaderGenerator.h"
#include "rei_data_assets/render/RendererSettings.h"

#include "Modules/Assets/Core/AssetIds.h"
#include "Modules/Assets/Types/TextAsset.h"
#include <algorithm>
#include <string_view>
#include <vector>

namespace rei::render
{
    namespace
    {
        constexpr std::string_view UTF8_BOM = "\xEF\xBB\xBF";

        struct ShaderPragmas
        {
            bool MeshInstancing = false;
            bool LightingOnly = false;
            ShaderBlendMode BlendMode = ShaderBlendMode::Alpha;
        };

        ShaderPragmas ExtractShaderPragmas(std::string& content)
        {
            ShaderPragmas pragmas;
            for (size_t start = 0; start < content.size();)
            {
                const auto remaining = std::string_view(content).substr(start);
                const auto line = remaining.substr(0, remaining.find('\n'));
                const auto code = line.substr(0, line.find("//"));
                const auto first = code.find_first_not_of(" \t\r");
                if (first != std::string_view::npos)
                {
                    const auto directive = code.substr(first, code.find_last_not_of(" \t\r") - first + 1);
                    if (!directive.starts_with("#pragma rei ")) break;
                    if (directive == "#pragma rei mesh_instancing") pragmas.MeshInstancing = true;
                    else if (directive == "#pragma rei lighting_only") pragmas.LightingOnly = true;
                    else if (directive == "#pragma rei blend opaque") pragmas.BlendMode = ShaderBlendMode::Opaque;
                    else if (directive == "#pragma rei blend alpha") pragmas.BlendMode = ShaderBlendMode::Alpha;
                    else if (directive == "#pragma rei blend cutout") pragmas.BlendMode = ShaderBlendMode::Cutout;
                    else throw std::runtime_error("Unknown Rei shader pragma: " + std::string(directive));
                    std::fill_n(content.begin() + start, line.size(), ' ');
                }
                start += line.size() + 1;
            }
            return pragmas;
        }

        std::string BuildIncludeBlock(const std::string& blockName, const std::vector<std::string>& includeAssetIds)
        {
            std::string block = "\n// --- SHADER " + blockName + " INCLUDES START ---\n";

            for (const auto& includeAssetId : includeAssetIds)
            {
                const auto includeAsset = GetAssetManager().GetById<assets::TextAsset>(includeAssetId);
                REI_THROW_IF(!includeAsset.IsLoaded(), "Unable to load shader include: " + includeAssetId);
                auto source = std::string_view(includeAsset->GetValue());
                if (source.starts_with(UTF8_BOM)) source.remove_prefix(UTF8_BOM.size());
                block += '\n';
                block += source;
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
        if (content.starts_with(UTF8_BOM)) content.erase(0, UTF8_BOM.size());

        const auto pragmas = ExtractShaderPragmas(content);
        return {ComposeVertexSource(content), ComposeFragmentSource(content),
            pragmas.MeshInstancing ? ComposeVertexSource(content, true) : std::string{}, pragmas.BlendMode, pragmas.LightingOnly};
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
