#include "pch.h"
#include "Shader.h"

const rei::render::Shader* rei::render::Shader::GetMeshInstancedVariant() const
{
    if (_id == 0 || !SupportsMeshInstancing()) return nullptr;
    if (_meshInstancingChecked) return _meshInstancedVariant.get();
    _meshInstancingChecked = true;

    _meshInstancedVariant = CreateVariant(_meshInstancedVertexSource, _fragmentSource);
    return _meshInstancedVariant.get();
}

const rei::render::Shader& rei::render::Shader::GetLightingOnlyVariant() const
{
    if (_id == 0 || !_supportsLightingOnly) return *this;
    if (!_lightingOnlyChecked)
    {
        _lightingOnlyChecked = true;
        auto fragment = _fragmentSource;
        const auto headerEnd = fragment.find('\n');
        fragment.insert(headerEnd + 1, "#define REI_LIGHTING_ONLY\n");
        _lightingOnlyVariant = CreateVariant(_vertexSource, std::move(fragment));
        if (_lightingOnlyVariant) _lightingOnlyVariant->_meshInstancedVertexSource = _meshInstancedVertexSource;
    }
    return _lightingOnlyVariant ? *_lightingOnlyVariant : *this;
}

std::unique_ptr<rei::render::Shader> rei::render::Shader::CreateVariant(const std::string& vertex, std::string fragment) const
{
    auto variant = std::make_unique<Shader>();
    variant->_vertexSource = vertex;
    variant->_fragmentSource = std::move(fragment);
    variant->_blendMode = _blendMode;
    try
    {
        variant->PostLoad();
    }
    catch (const std::runtime_error&)
    {
        return nullptr;
    }
    return variant;
}
