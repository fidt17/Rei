#pragma once

#include "ShaderBlendMode.h"
#include <string>

namespace rei::render
{
    class ShaderGenerator
    {
    public:
        struct Sources
        {
            std::string Vertex;
            std::string Fragment;
            std::string MeshInstancedVertex;
            ShaderBlendMode BlendMode;
            bool LightingOnly;
        };

        REI_API static ShaderGenerator& GetInstance();

        REI_API void Initialize();

        Sources ComposeSources(std::string content) const;
        REI_API std::string ComposeVertexSource(const std::string& content) const;
        REI_API std::string ComposeFragmentSource(const std::string& content) const;

    private:
        std::string ComposeVertexSource(const std::string& content, bool meshInstanced) const;

        bool _isInitialized = false;
        std::string _commonIncludes;
        std::string _vertexIncludes;
        std::string _fragmentIncludes;
    };
}
