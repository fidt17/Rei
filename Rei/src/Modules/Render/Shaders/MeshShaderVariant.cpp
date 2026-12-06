#include "pch.h"
#include "Shader.h"

const rei::render::Shader* rei::render::Shader::GetMeshInstancedVariant() const
{
    if (_meshInstancingChecked || _id == 0) return _meshInstancedVariant.get();
    _meshInstancingChecked = true;

    constexpr std::string_view modelUniform = "uniform mat4 _Model;";
    const auto position = _vertexSource.find(modelUniform);
    if (position == std::string::npos) return nullptr;

    auto variant = std::make_unique<Shader>();
    variant->_vertexSource = _vertexSource;
    variant->_vertexSource.replace(position, modelUniform.size(), "layout(location = 3) in mat4 _Model;");
    variant->_fragmentSource = _fragmentSource;
    try
    {
        variant->PostLoad();
        _meshInstancedVariant = std::move(variant);
    }
    catch (const std::runtime_error&)
    {
        return nullptr;
    }
    return _meshInstancedVariant.get();
}
