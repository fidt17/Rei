#include "pch.h"
#include "Common/Profiling/ProfileMarkers.h"
#include "Material.h"

#include "glad/glad.h"
#include "glm/gtc/type_ptr.hpp"
#include <type_traits>

namespace rei::render
{
    Material::Material(resources::BinaryReader& reader)
    {
        try
        {
            const auto rawData = reader.GetStr();
            const auto data = nlohmann::json::parse(rawData);

            if (!data.contains("ShaderAssetId") || !data.at("ShaderAssetId").is_string())
            {
                LOG_ERROR("Material asset is missing valid 'ShaderAssetId'.")
                return;
            }

            const auto shaderAssetId = data.at("ShaderAssetId").get<std::string>();
            if (shaderAssetId.empty())
            {
                LOG_ERROR("Material asset has empty 'ShaderAssetId'.")
                return;
            }

            _shader = GetAssetManager().GetById<Shader>(shaderAssetId);
            if (!_shader.IsLoaded())
            {
                LOG_ERROR("Failed to load shader '{}' for material.", shaderAssetId)
            }

            LoadSerializableFields(data);
            // Resolve texture dependencies while scene workers suppress GPU PostLoad.
            for (auto& [name, binding] : _propertyBindings)
            {
                auto* texture = std::get_if<TextureBinding>(&binding);
                if (texture == nullptr || texture->Asset.Id.empty()) continue;
                texture->Asset = GetAssetManager().GetById<Texture>(texture->Asset.Id);
            }
        }
        catch (const std::exception& e)
        {
            LOG_ERROR("Failed to parse material asset. Error: {}", e.what())
        }
    }

    Material::Material(const assets::AssetRef<Shader>& shader)
        : _shader(shader)
    {
    }

    nlohmann::json Material::REI_GET() const
    {
        std::vector<std::pair<std::string, nlohmann::json>> orderedProperties;
        orderedProperties.reserve(_properties.size());
        for (const auto& [key, value] : _properties)
        {
            orderedProperties.emplace_back(key, value);
        }
        std::sort(orderedProperties.begin(), orderedProperties.end(), [](const auto& lhs, const auto& rhs)
        {
            return lhs.first < rhs.first;
        });

        auto properties = nlohmann::json::object();
        for (const auto& [key, value] : orderedProperties)
        {
            properties[key] = value;
        }

        nlohmann::json data;
        data["ShaderAssetId"] = _shader.Id;
        data["UseDepth"] = _useDepth;
        data["SortingOrder"] = _sortingOrder;
        data["Properties"] = properties;
        return data;
    }

    void Material::REI_SET(const nlohmann::json& data)
    {
        LoadSerializableFields(data);
    }

    void Material::Use() const
    {
        if (!_shader.IsLoaded())
        {
            LOG_ERROR("Shader {} is not loaded. Cannot use this material", _shader.Id);
            return;
        }

        Use(GetShader());
    }

    void Material::Use(const Shader& shader) const
    {
        REI_PROFILE_SCOPE(profiling::markers::MATERIAL.Id);
        profiling::Count(profiling::markers::MATERIAL_BINDS.Id);
        Shader::UniformBatch uniforms(shader, true, Shader::UniformBatch::UploadPolicy::Material);
        profiling::UniformPhaseScope phase(profiling::UniformPhase::Material);
        SyncShaderBindings(shader);
        shader.RestoreUnusedMaterialUniforms();

        if (UseDepth())
        {
            glEnable(GL_DEPTH_TEST);
        }
        else
        {
            glDisable(GL_DEPTH_TEST);
        }
    }

    assets::AssetRef<Shader>& Material::GetShaderAsset()
    {
        return _shader;
    }

    const assets::AssetRef<Shader>& Material::GetShaderAsset() const
    {
        return _shader;
    }

    const Shader& Material::GetShader() const
    {
        return *_shader.Get();
    }

    std::vector<assets::AssetRef<Texture>>& Material::GetTextures()
    {
        return _textures;
    }

    bool Material::UseDepth() const
    {
        return _useDepth;
    }

    void Material::SetDepth(const bool value)
    {
        _useDepth = value;
    }

    i32 Material::GetInt(const std::string& name, const i32 fallback) const
    {
        const auto property = _properties.find(name);
        if (property == _properties.end() || !property->second.is_number()) return fallback;
        return property->second.get<i32>();
    }

    f32 Material::GetFloat(const std::string& name, const f32 fallback) const
    {
        const auto property = _properties.find(name);
        if (property == _properties.end() || !property->second.is_number()) return fallback;
        return property->second.get<f32>();
    }

    void Material::SetInt(const std::string& name, const i32 value)
    {
        profiling::Count(profiling::markers::PROPERTY_WRITES.Id);
        if (name.empty() || HasPropertyValue(name, value)) return;
        _properties[name] = value;
        UpdatePropertyBinding(name, _properties.at(name));
    }

    void Material::SetFloat(const std::string& name, const f32 value)
    {
        profiling::Count(profiling::markers::PROPERTY_WRITES.Id);
        if (name.empty() || HasPropertyValue(name, value)) return;
        _properties[name] = value;
        UpdatePropertyBinding(name, _properties.at(name));
    }

    void Material::SetColor(const std::string& name, const Color& value)
    {
        profiling::Count(profiling::markers::PROPERTY_WRITES.Id);
        if (name.empty()) return;
        if (const auto entry = _propertyBindings.find(name); entry != _propertyBindings.end())
        {
            const auto* color = std::get_if<ColorBinding>(&entry->second);
            if (color && std::memcmp(&color->Authored, &value, sizeof(Color)) == 0) return;
        }

        _properties[name] = nlohmann::json::object({
            {"r", value.r},
            {"g", value.g},
            {"b", value.b},
            {"a", value.a}
        });
        UpdatePropertyBinding(name, _properties.at(name));
    }

    void Material::SetVector3(const std::string& name, const math::Vector3& value)
    {
        profiling::Count(profiling::markers::PROPERTY_WRITES.Id);
        if (name.empty() || HasPropertyValue(name, value)) return;
        _properties[name] = {{"x", value.x}, {"y", value.y}, {"z", value.z}};
        _propertyBindings[name] = value;
    }

    void Material::SetMatrix4f(const std::string& name, const glm::mat4& value)
    {
        profiling::Count(profiling::markers::PROPERTY_WRITES.Id);
        if (name.empty() || HasPropertyValue(name, value)) return;
        const auto data = glm::value_ptr(value);
        _properties[name] = std::vector<f32>(data, data + 16);
        _propertyBindings[name] = value;
    }

    void Material::SetTexture(const std::string& name, const assets::AssetRef<Texture>& texture)
    {
        profiling::Count(profiling::markers::PROPERTY_WRITES.Id);
        if (name.empty()) return;

        _properties[name] = nlohmann::json::object({
            {"Id", texture.Id}
        });
        UpdatePropertyBinding(name, _properties.at(name));
        std::get<TextureBinding>(_propertyBindings.at(name)).Asset = texture;
    }

    void Material::ClearProperty(const std::string& name)
    {
        if (name.empty()) return;
        _properties.erase(name);
        _propertyBindings.erase(name);
    }

    assets::AssetRef<Material> Material::CreateInstanceFrom(const Material& source)
    {
        auto material = GetAssetManager().CreateAsset<Material>(source._shader);
        material->_useDepth = source._useDepth;
        material->_sortingOrder = source._sortingOrder;
        material->_textures = source._textures;
        material->_properties = source._properties;
        material->_propertyBindings = source._propertyBindings;

        return material;
    }

    void Material::SyncShaderBindings(const Shader& shader) const
    {
        auto boundTextureUniforms = BindTextures(shader);
        auto textureSlot = static_cast<i32>(_textures.size());
        ApplyShaderProperties(shader, boundTextureUniforms, textureSlot);
        BindMissingTextureUniforms(shader, boundTextureUniforms, textureSlot);
    }

    const assets::AssetRef<Texture>& Material::GetWhiteFallbackTexture() const
    {
        if (!_whiteFallback.IsLoaded())
        {
            _whiteFallback.Id = REI_WHITE_FALLBACK_TEXTURE_ID;
            _whiteFallback = GetAssetManager().GetById<Texture>(_whiteFallback.Id);
        }
        if (!_whiteFallback.IsLoaded()) LOG_ERROR("White fallback texture '{}' is not loaded.", REI_WHITE_FALLBACK_TEXTURE_ID)
        return _whiteFallback;
    }

    std::unordered_set<std::string> Material::BindTextures(const Shader& shader) const
    {
        REI_PROFILE_SCOPE(profiling::markers::MATERIAL_TEXTURES.Id);
        std::unordered_set<std::string> boundTextureUniforms;
        u32 diffuseNr = 1;
        u32 specularNr = 1;
        u32 normalNr = 1;
        u32 heightNr = 1;

        for (u32 i = 0; i < _textures.size(); i++)
        {
            if (!_textures[i].IsLoaded())
            {
                LOG_ERROR("Texture {} is not loaded", _textures[i].Id)
                continue;
            }
            const auto texturePtr = _textures[i].Get();

            std::string number;
            std::string textureName;
            switch (const TextureType textureType = texturePtr->GetType())
            {
            case Diffuse:
                number = std::to_string(diffuseNr++);
                textureName = "texture_diffuse";
                break;
            case Specular:
                number = std::to_string(specularNr++);
                textureName = "texture_specular";
                break;
            case Normal:
                number = std::to_string(normalNr++);
                textureName = "texture_normal";
                break;
            case Height:
                number = std::to_string(heightNr++);
                textureName = "texture_height";
                break;
            default:
                LOG_ERROR("Unknown texture type: {}", static_cast<i32>(textureType))
                continue;
            }

            const auto uniformName = textureName + number;
            shader.SetInt(uniformName, i);
            texturePtr->Use(i);
            boundTextureUniforms.insert(uniformName);
        }

        return boundTextureUniforms;
    }

    void Material::ApplyShaderProperties(const Shader& shader, std::unordered_set<std::string>& boundTextureUniforms, i32& textureSlot) const
    {
        REI_PROFILE_SCOPE(profiling::markers::MATERIAL_PROPERTIES.Id);
        for (const auto& [uniformName, binding] : _propertyBindings)
        {
            if (uniformName == Shader::AMBIENT_OCCLUSION_MAP || uniformName == Shader::AMBIENT_OCCLUSION_ENABLED) continue;
            const auto location = shader.GetLocation(uniformName);
            if (location < 0) continue;
            std::visit([&](const auto& value)
            {
                using T = std::decay_t<decltype(value)>;
                if constexpr (std::is_same_v<T, i32>)
                {
                    shader.SetInt(location, value);
                }
                else if constexpr (std::is_same_v<T, f32>)
                {
                    shader.SetFloat(location, value);
                }
                else if constexpr (std::is_same_v<T, ColorBinding>)
                {
                    shader.SetLinearColor(location, value.Linear);
                }
                else if constexpr (std::is_same_v<T, math::Vector3>)
                {
                    shader.SetVector3(location, value);
                }
                else if constexpr (std::is_same_v<T, glm::mat4>)
                {
                    shader.SetMatrix4f(location, value);
                }
                else if constexpr (std::is_same_v<T, TextureBinding>)
                {
                    auto& texture = value.Asset;
                    if (!texture.Id.empty() && !texture.IsLoaded()) texture = GetAssetManager().GetById<Texture>(texture.Id);
                    const auto& resolved = texture.IsLoaded() ? texture : GetWhiteFallbackTexture();
                    if (!resolved.IsLoaded()) return;
                    shader.SetInt(location, textureSlot);
                    resolved->Use(textureSlot++);
                    boundTextureUniforms.insert(uniformName);
                }
            }, binding);
        }
    }

    void Material::BindMissingTextureUniforms(const Shader& shader, const std::unordered_set<std::string>& boundTextureUniforms, i32& textureSlot) const
    {
        REI_PROFILE_SCOPE(profiling::markers::MATERIAL_FALLBACK_TEXTURES.Id);
        const auto& samplerUniformNames = shader.GetUniformNamesByType(GL_SAMPLER_2D);
        for (const auto& uniformName : samplerUniformNames)
        {
            if (uniformName.empty() || uniformName == Shader::AMBIENT_OCCLUSION_MAP || boundTextureUniforms.contains(uniformName)) continue;
            const auto& fallbackTexture = GetWhiteFallbackTexture();
            if (!fallbackTexture.IsLoaded()) return;
            shader.SetInt(uniformName, textureSlot);
            fallbackTexture->Use(textureSlot++);
        }
    }

    void Material::UpdatePropertyBinding(const std::string& name, const nlohmann::json& value)
    {
        f32 floatValue = 0;
        i32 intValue = 0;
        bool isInteger = false;
        Color color = Color::White();
        math::Vector3 vector;
        glm::mat4 matrix;
        std::string textureId;
        if (TryReadNumber(value, floatValue, intValue, isInteger))
        {
            if (isInteger) _propertyBindings[name] = intValue;
            else _propertyBindings[name] = floatValue;
        }
        else if (TryReadColor(value, color))
        {
            _propertyBindings[name] = ColorBinding{color, color.ToLinear()};
        }
        else if (TryReadVector3(value, vector))
        {
            _propertyBindings[name] = vector;
        }
        else if (TryReadMatrix(value, matrix))
        {
            _propertyBindings[name] = matrix;
        }
        else if (TryReadTextureAssetId(value, textureId))
        {
            auto& binding = _propertyBindings[name];
            auto* textureBinding = std::get_if<TextureBinding>(&binding);
            if (!textureBinding) textureBinding = &binding.emplace<TextureBinding>();
            auto& texture = textureBinding->Asset;
            if (texture.Id != textureId)
            {
                texture.Id = std::move(textureId);
                texture.Reset();
            }
        }
        else
        {
            _propertyBindings.erase(name);
        }
    }

    void Material::LoadSerializableFields(const nlohmann::json& data)
    {
        if (data.contains("ShaderAssetId") && data.at("ShaderAssetId").is_string())
        {
            const auto shaderAssetId = data.at("ShaderAssetId").get<std::string>();
            if (_shader.Id != shaderAssetId || (!shaderAssetId.empty() && !_shader.IsLoaded()))
            {
                _shader = shaderAssetId.empty()
                    ? assets::AssetRef<Shader>()
                    : GetAssetManager().GetById<Shader>(shaderAssetId);
            }
        }

        if (data.contains("UseDepth") && data.at("UseDepth").is_boolean())
        {
            _useDepth = data.at("UseDepth").get<bool>();
        }

        if (data.contains("SortingOrder") && data.at("SortingOrder").is_number_integer())
        {
            _sortingOrder = data.at("SortingOrder").get<i32>();
        }

        if (!data.contains("Properties") || !data.at("Properties").is_object()) return;

        const auto& properties = data.at("Properties");
        std::erase_if(_properties, [&](const auto& current)
        {
            if (properties.contains(current.first)) return false;
            _propertyBindings.erase(current.first);
            return true;
        });

        for (const auto& [uniformName, value] : properties.items())
        {
            if (uniformName.empty()) continue;
            const auto current = _properties.find(uniformName);
            if (current != _properties.end() && current->second.type() == value.type() && current->second == value) continue;

            _properties.insert_or_assign(uniformName, value);
            UpdatePropertyBinding(uniformName, value);
        }
    }

    bool Material::TryReadNumber(const nlohmann::json& value, f32& outFloatValue, i32& outIntValue, bool& isInteger)
    {
        isInteger = false;

        if (value.is_number_integer())
        {
            outIntValue = value.get<i32>();
            isInteger = true;
            return true;
        }

        if (value.is_number_unsigned())
        {
            outIntValue = static_cast<i32>(value.get<u32>());
            isInteger = true;
            return true;
        }

        if (!value.is_number_float()) return false;

        outFloatValue = value.get<f32>();
        return true;
    }

    bool Material::TryReadColor(const nlohmann::json& value, Color& outColor)
    {
        if (!value.is_object()) return false;
        if (!value.contains("r") || !value.contains("g") || !value.contains("b")) return false;

        if (!value.at("r").is_number() || !value.at("g").is_number() || !value.at("b").is_number()) return false;
        if (value.contains("a") && !value.at("a").is_number()) return false;

        outColor.r = value.at("r").get<f32>();
        outColor.g = value.at("g").get<f32>();
        outColor.b = value.at("b").get<f32>();
        outColor.a = value.contains("a") ? value.at("a").get<f32>() : 1.0f;

        return true;
    }

    bool Material::TryReadVector3(const nlohmann::json& value, math::Vector3& outVector)
    {
        if (!value.is_object() || !value.contains("x") || !value.contains("y") || !value.contains("z")) return false;
        if (!value.at("x").is_number() || !value.at("y").is_number() || !value.at("z").is_number()) return false;
        outVector = {value.at("x").get<f32>(), value.at("y").get<f32>(), value.at("z").get<f32>()};
        return true;
    }

    bool Material::TryReadMatrix(const nlohmann::json& value, glm::mat4& outMatrix)
    {
        if (!value.is_array() || value.size() != 16 || !std::ranges::all_of(value, [](const auto& v) { return v.is_number(); })) return false;
        const auto components = value.get<std::array<f32, 16>>();
        outMatrix = glm::make_mat4(components.data());
        return true;
    }

    bool Material::TryReadTextureAssetId(const nlohmann::json& value, std::string& outTextureAssetId)
    {
        if (!value.is_object()) return false;
        if (!value.contains("Id") || !value.at("Id").is_string()) return false;

        outTextureAssetId = value.at("Id").get<std::string>();
        return true;
    }
}
