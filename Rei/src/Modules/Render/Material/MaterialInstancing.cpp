#include "pch.h"
#include "Material.h"

bool rei::render::Material::SupportsMeshInstancing() const
{
    if (!_useDepth || _propertyBindings.contains("_Model")) return false;
    const auto* shader = _shader.Get();
    return shader != nullptr && shader->GetBlendMode() == ShaderBlendMode::Opaque && shader->SupportsMeshInstancing();
}
