#pragma once
#include "Modules/Render/Color/Color.h"
#include "ShaderBlendMode.h"
#include "UniformValueCache.h"
#include <array>
#include <limits>
#include <memory>
#include <vector>
#include <unordered_map>

namespace rei::render
{
    class Shader
    {
    public:
        // Batches may nest/interleave. Standalone setters still bind their program.
        class UniformBatch
        {
        public:
            enum class UploadPolicy { Always, Changed, Material };
            REI_API explicit UniformBatch(const Shader& shader, bool bindProgram = true);
            REI_API UniformBatch(const Shader& shader, bool bindProgram, UploadPolicy policy);
            REI_API ~UniformBatch();
            UniformBatch(const UniformBatch&) = delete;
            UniformBatch& operator=(const UniformBatch&) = delete;

        private:
            const Shader* _previous;
            const Shader* _previousCachedWriter;
            const Shader* _previousMaterialWriter;
        };

        REI_API Shader() = default;
        REI_API explicit Shader(resources::BinaryReader& reader);
        Shader(const Shader& other) = delete;
        Shader& operator=(const Shader& other) = delete;
        REI_API Shader(Shader&& other) noexcept;
        REI_API Shader& operator=(Shader&& other) noexcept;
        REI_API ~Shader();

        // A public bind permits raw GL writes and discards known uniform values.
        REI_API void Use() const;
        REI_API void Delete() const;

        REI_API i32 GetLocation(const std::string& name) const;
        REI_API void SetInt(const std::string& name, i32 value) const;
        REI_API void SetFloat(const std::string& name, f32 value) const;
        REI_API void SetVector3(const std::string& name, const math::Vector3& value) const;
        REI_API void SetColor(const std::string& name, const Color& value) const;
        REI_API void SetMatrix4f(const std::string& name, glm::mat4 value) const;

        // Locations belong to this program revision. Linear colors are already decoded.
        REI_API void SetInt(i32 location, i32 value) const;
        REI_API void SetFloat(i32 location, f32 value) const;
        REI_API void SetVector3(i32 location, const math::Vector3& value) const;
        REI_API void SetLinearColor(i32 location, const Color& value) const;
        REI_API void SetMatrix4f(i32 location, const glm::mat4& value) const;
        // Call after external/raw GL program bindings; the next setter binds its program.
        REI_API static void InvalidateProgramBinding();
        static i32 GetSpotShadowTextureUnit();
        static i32 GetDirectionalShadowTextureUnit() { return GetSpotShadowTextureUnit() - 1; }
        static i32 GetAmbientOcclusionTextureUnit() { return GetSpotShadowTextureUnit() - 2; }
        static constexpr const char* AMBIENT_OCCLUSION_MAP = "_ReiAmbientOcclusionMap";
        static constexpr const char* AMBIENT_OCCLUSION_ENABLED = "_ReiAmbientOcclusionEnabled";

        REI_API void SetViewMatrices(const glm::mat4& projectionMatrix, const glm::mat4& viewMatrix, const glm::mat4& modelMatrix) const;
        REI_API void PostLoad();
        REI_API u64 GetProgramRevision() const { return _programRevision; }
        // References expire when the program is deleted, moved or recreated.
        REI_API const std::vector<std::string>& GetUniformNamesByType(u32 uniformType) const;
        
        ShaderBlendMode GetBlendMode() const { return _blendMode; }
        bool SupportsMeshInstancing() const { return !_meshInstancedVertexSource.empty(); }
        const Shader* GetMeshInstancedVariant() const;
        const Shader& GetLightingOnlyVariant() const;

        static REI_API Shader CreateInstanceFrom(const Shader& source);
        
    private:
        friend class LightShaderBindings;
        friend class Material;

        struct MaterialUniform
        {
            i32 Location;
            UniformValueCache::Kind Kind;
            u64 LastUse;
            i32 IntDefault = 0;
            std::array<f32, 16> FloatDefault{};
        };

        std::unique_ptr<Shader> CreateVariant(const std::string& vertex, std::string fragment) const;
        void CacheUniformNames();
        u64 GetUniformCacheRevision() const;
        void TrackMaterialUniform(i32 location, UniformValueCache::Kind kind) const;
        void ReleaseMaterialUniform(i32 location) const;
        void RestoreUnusedMaterialUniforms() const;
        void RefreshUniformCache() const;
        void Bind() const;
        bool PrepareUniform(i32 location) const;
        bool PrepareUniform(i32 location, UniformValueCache::Kind kind, const void* value, size_t bytes) const;

        mutable UniformValueCache _uniformValues;
        mutable u64 _materialUse = 0;
        mutable i32 _firstMaterialUniform = std::numeric_limits<i32>::max();
        mutable i32 _lastMaterialUniform = -1;
        mutable std::vector<i32> _materialUniformIndices;
        mutable std::vector<MaterialUniform> _materialUniforms;
        mutable u64 _uniformEpoch = 0;
        mutable u32 _id = 0;
        mutable u64 _programRevision = 0;
        mutable std::unordered_map<std::string, i32> _locations;
        mutable std::unordered_map<u32, std::vector<std::string>> _uniformNamesByType;

        std::string _vertexSource;
        std::string _fragmentSource;
        std::string _meshInstancedVertexSource;
        ShaderBlendMode _blendMode = ShaderBlendMode::Alpha;
        mutable std::unique_ptr<Shader> _meshInstancedVariant;
        mutable bool _meshInstancingChecked = false;
        bool _supportsLightingOnly = false;
        mutable std::unique_ptr<Shader> _lightingOnlyVariant;
        mutable bool _lightingOnlyChecked = false;
    };
}
