#include "pch.h"
#include "Shader.h"

const rei::render::Shader* rei::render::Shader::GetMeshInstancedVariant() const
{
    if (_id == 0 || !SupportsMeshInstancing()) return nullptr;
    if (_meshInstancingChecked) return _meshInstancedVariant.get();
    _meshInstancingChecked = true;

    auto variant = std::make_unique<Shader>();
    variant->_vertexSource = _meshInstancedVertexSource;
    variant->_fragmentSource = _fragmentSource;
    variant->_blendMode = _blendMode;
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
