#include "pch.h"
#include "Material.h"

#include "Modules/Assets/Core/AssetIds.h"

bool rei::render::Material::SupportsMeshInstancing() const
{
    if (!_useDepth || _propertyBindings.contains("_Model")) return false;
    const bool lit = _shader.Id == REI_SHADER_SIMPLE_LIT_ASSET_ID;
    if (!lit && _shader.Id != REI_SHADER_COLOR_ASSET_ID) return false;

    const auto color = _propertyBindings.find("_Color");
    if (color == _propertyBindings.end()) return false;
    const auto* binding = std::get_if<ColorBinding>(&color->second);
    if (binding == nullptr || binding->Authored.a != 1) return false;
    if (!lit) return true;

    const auto mainTexture = _propertyBindings.find("_MainTex");
    if (mainTexture == _propertyBindings.end()) return true;
    const auto* texture = std::get_if<TextureBinding>(&mainTexture->second);
    if (texture == nullptr) return false;
    const auto* asset = texture->Asset.Get();
    return asset != nullptr && asset->IsOpaque();
}
