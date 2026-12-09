#pragma once
#include <unordered_map>
#include <map>
#include <unordered_set>
#include <variant>
#include <cstring>

#include "glm/mat4x4.hpp"
#include "Modules/Render/Shaders/Shader.h"
#include "Modules/Render/Textures/Texture.h"

namespace rei::render
{
    class Material
    {
    public:
        REI_API Material() = default;
        REI_API Material(resources::BinaryReader& reader);
        REI_API Material(const assets::AssetRef<Shader>& shader);
        REI_API nlohmann::json REI_GET() const;
        REI_API void REI_SET(const nlohmann::json& data);

        REI_API void Use() const;
        bool SupportsMeshInstancing() const;

        REI_API assets::AssetRef<Shader>& GetShaderAsset();
        REI_API const assets::AssetRef<Shader>& GetShaderAsset() const;
        REI_API const Shader& GetShader() const;
        REI_API std::vector<assets::AssetRef<Texture>>& GetTextures();

        REI_API bool UseDepth() const;
        REI_API void SetDepth(bool value);
        REI_API i32 GetInt(const std::string& name, i32 fallback = 0) const;
        REI_API f32 GetFloat(const std::string& name, f32 fallback = 0) const;

        // Setters update CPU properties; Use binds them before each draw.
        REI_API void SetInt(const std::string& name, i32 value);
        REI_API void SetFloat(const std::string& name, f32 value);
        REI_API void SetColor(const std::string& name, const Color& value);
        REI_API void SetVector3(const std::string& name, const math::Vector3& value);
        REI_API void SetMatrix4f(const std::string& name, const glm::mat4& value);
        REI_API void SetTexture(const std::string& name, const assets::AssetRef<Texture>& texture);
        REI_API void ClearProperty(const std::string& name);

        REI_API void SetSortingOrder(const i32 value) { _sortingOrder = value; }
        REI_API i32 GetSortingOrder() const { return _sortingOrder; }

        static REI_API assets::AssetRef<Material> CreateInstanceFrom(const Material& source);

    private:
        template <typename T>
        bool HasPropertyValue(const std::string& name, const T& value) const
        {
            const auto property = _propertyBindings.find(name);
            if (property == _propertyBindings.end()) return false;
            const auto current = std::get_if<T>(&property->second);
            return current != nullptr && std::memcmp(current, &value, sizeof(T)) == 0;
        }

        friend class GeometryMeshPass;
        friend class ShadowDepthPass;
        friend class DepthNormalsPass;
        void Use(const Shader& shader) const;
        void SyncShaderBindings(const Shader& shader) const;
        const assets::AssetRef<Texture>& GetWhiteFallbackTexture() const;
        std::unordered_set<std::string> BindTextures(const Shader& shader) const;
        void ApplyShaderProperties(const Shader& shader, std::unordered_set<std::string>& boundTextureUniforms, i32& textureSlot) const;
        void BindMissingTextureUniforms(const Shader& shader, const std::unordered_set<std::string>& boundTextureUniforms, i32& textureSlot) const;
        void LoadSerializableFields(const nlohmann::json& data);
        void UpdatePropertyBinding(const std::string& name, const nlohmann::json& value);

        static bool TryReadNumber(const nlohmann::json& value, f32& outFloatValue, i32& outIntValue, bool& isInteger);
        static bool TryReadColor(const nlohmann::json& value, Color& outColor);
        static bool TryReadVector3(const nlohmann::json& value, math::Vector3& outVector);
        static bool TryReadMatrix(const nlohmann::json& value, glm::mat4& outMatrix);
        static bool TryReadTextureAssetId(const nlohmann::json& value, std::string& outTextureAssetId);

    private:
        struct ColorBinding
        {
            Color Authored;
            Color Linear;
        };

        struct TextureBinding
        {
            // Use() only updates the resolved asset cache, not the property value.
            mutable assets::AssetRef<Texture> Asset;
        };
        using PropertyBinding = std::variant<i32, f32, ColorBinding, math::Vector3, glm::mat4, TextureBinding>;

        assets::AssetRef<Shader> _shader;
        std::vector<assets::AssetRef<Texture>> _textures = {};
        std::unordered_map<std::string, nlohmann::json> _properties = {};
        // Sorted typed values are updated by writes, never rebuilt in Use.
        std::map<std::string, PropertyBinding> _propertyBindings;
        mutable assets::AssetRef<Texture> _whiteFallback;

        bool _useDepth = true;
        i32 _sortingOrder = SORTING_ORDER_DEFAULT;
    };
}
