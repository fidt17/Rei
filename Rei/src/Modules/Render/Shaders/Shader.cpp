#include "pch.h"
#include "Common/Profiling/ProfileMarkers.h"
#include "Shader.h"

#include "ShaderGenerator.h"
#include "ShaderUtility.h"
#include "glad/glad.h"
#include "glm/gtc/type_ptr.hpp"
#include <algorithm>
#include <atomic>
#include "GLFW/glfw3.h"

namespace
{
    thread_local const rei::render::Shader* uniformBatchShader = nullptr;
    thread_local const rei::render::Shader* cachedUniformWriter = nullptr;
    thread_local const rei::render::Shader* materialUniformWriter = nullptr;
    thread_local u64 uniformEpoch = 0;
    thread_local const rei::render::Shader* boundShader = nullptr;
    thread_local const void* boundContext = nullptr;

    bool IsProgramBound(const rei::render::Shader& shader)
    {
        return boundShader == &shader && boundContext == glfwGetCurrentContext();
    }
}

namespace rei::render
{

    Shader::Shader(resources::BinaryReader& reader)
    {
        auto sources = ShaderGenerator::GetInstance().ComposeSources(reader.GetStr());
        _vertexSource = std::move(sources.Vertex);
        _fragmentSource = std::move(sources.Fragment);
        _meshInstancedVertexSource = std::move(sources.MeshInstancedVertex);
        _blendMode = sources.BlendMode;
        _supportsLightingOnly = sources.LightingOnly;
    }

    Shader::Shader(Shader&& other) noexcept
        : _materialUse(other._materialUse),
          _firstMaterialUniform(std::exchange(other._firstMaterialUniform, std::numeric_limits<i32>::max())),
          _lastMaterialUniform(std::exchange(other._lastMaterialUniform, -1)),
          _materialUniformIndices(std::move(other._materialUniformIndices)),
          _materialUniforms(std::move(other._materialUniforms)),
          _id(other._id),
          _programRevision(other._programRevision),
          _locations(std::move(other._locations)),
          _uniformNamesByType(std::move(other._uniformNamesByType)),
          _vertexSource(std::move(other._vertexSource)),
          _fragmentSource(std::move(other._fragmentSource)),
          _meshInstancedVertexSource(std::move(other._meshInstancedVertexSource)),
          _blendMode(other._blendMode),
          _meshInstancedVariant(std::move(other._meshInstancedVariant)),
          _meshInstancingChecked(std::exchange(other._meshInstancingChecked, false)),
          _supportsLightingOnly(other._supportsLightingOnly),
          _lightingOnlyVariant(std::move(other._lightingOnlyVariant)),
          _lightingOnlyChecked(std::exchange(other._lightingOnlyChecked, false))
    {
        other._id = 0;
        other._programRevision = 0;
        other._locations.clear();
        other._uniformNamesByType.clear();
    }

    Shader& Shader::operator=(Shader&& other) noexcept
    {
        if (this == &other)
        {
            return *this;
        }

        Delete();
        _materialUse = other._materialUse;
        _firstMaterialUniform = std::exchange(other._firstMaterialUniform, std::numeric_limits<i32>::max());
        _lastMaterialUniform = std::exchange(other._lastMaterialUniform, -1);
        _materialUniformIndices = std::move(other._materialUniformIndices);
        _materialUniforms = std::move(other._materialUniforms);
        _id = other._id;
        _programRevision = other._programRevision;
        _vertexSource = std::move(other._vertexSource);
        _fragmentSource = std::move(other._fragmentSource);
        _meshInstancedVertexSource = std::move(other._meshInstancedVertexSource);
        _blendMode = other._blendMode;
        _meshInstancedVariant = std::move(other._meshInstancedVariant);
        _meshInstancingChecked = std::exchange(other._meshInstancingChecked, false);
        _supportsLightingOnly = other._supportsLightingOnly;
        _lightingOnlyVariant = std::move(other._lightingOnlyVariant);
        _lightingOnlyChecked = std::exchange(other._lightingOnlyChecked, false);
        _locations = std::move(other._locations);
        _uniformNamesByType = std::move(other._uniformNamesByType);
        other._id = 0;
        other._programRevision = 0;
        other._locations.clear();
        other._uniformNamesByType.clear();

        return *this;
    }

    Shader::~Shader()
    {
        Delete();
    }

    void Shader::PostLoad()
    {
        if (_id == 0)
        {
            _id = ShaderUtility().CreateShaderProgram(_vertexSource.c_str(), _fragmentSource.c_str());
            if (_id == 0) throw std::runtime_error("Failed to create shader program");
            static std::atomic<u64> nextProgramRevision{0};
            _programRevision = ++nextProgramRevision;
            CacheUniformNames();
            const auto& shadowSamplers = GetUniformNamesByType(GL_SAMPLER_2D_ARRAY_SHADOW);
            if (std::ranges::find(shadowSamplers, "_SpotShadowDepth") != shadowSamplers.end())
                SetInt("_SpotShadowDepth", GetSpotShadowTextureUnit());
            if (std::ranges::find(shadowSamplers, "_DirectionalShadowDepth") != shadowSamplers.end())
                SetInt("_DirectionalShadowDepth", GetDirectionalShadowTextureUnit());
            const auto ambientOcclusion = GetLocation(AMBIENT_OCCLUSION_MAP);
            if (ambientOcclusion >= 0) SetInt(ambientOcclusion, GetAmbientOcclusionTextureUnit());
        }
    }

    i32 Shader::GetSpotShadowTextureUnit()
    {
        i32 unitCount;
        glGetIntegerv(GL_MAX_COMBINED_TEXTURE_IMAGE_UNITS, &unitCount);
        return unitCount - 1;
    }

    void Shader::Use() const
    {
        _uniformValues.Clear();
        Bind();
    }

    void Shader::Bind() const
    {
        glUseProgram(_id);
        boundShader = this;
        boundContext = glfwGetCurrentContext();
        profiling::Count(profiling::markers::SHADER_USE_CALLS.Id);
    }

    Shader::UniformBatch::UniformBatch(const Shader& shader, const bool bindProgram)
        : UniformBatch(shader, bindProgram, UploadPolicy::Always) {}

    Shader::UniformBatch::UniformBatch(const Shader& shader, const bool bindProgram, const UploadPolicy policy)
        : _previous(uniformBatchShader), _previousCachedWriter(cachedUniformWriter), _previousMaterialWriter(materialUniformWriter)
    {
        uniformBatchShader = &shader;
        cachedUniformWriter = policy == UploadPolicy::Changed ? &shader : nullptr;
        materialUniformWriter = policy == UploadPolicy::Material ? &shader : nullptr;
        if (materialUniformWriter) ++shader._materialUse;
        if (bindProgram && (shader._id == 0 || !IsProgramBound(shader))) shader.Bind();
    }

    Shader::UniformBatch::~UniformBatch()
    {
        uniformBatchShader = _previous;
        cachedUniformWriter = _previousCachedWriter;
        materialUniformWriter = _previousMaterialWriter;
    }

    void Shader::InvalidateProgramBinding()
    {
        boundShader = nullptr;
        boundContext = nullptr;
        ++uniformEpoch;
    }

    u64 Shader::GetUniformCacheRevision() const
    {
        RefreshUniformCache();
        return _uniformValues.GetRevision();
    }

    void Shader::RefreshUniformCache() const
    {
        if (_uniformEpoch == uniformEpoch) return;
        _uniformValues.Clear();
        _uniformEpoch = uniformEpoch;
    }

    bool Shader::PrepareUniform(const i32 location) const
    {
        if (_id == 0 || location < 0) return false;
        if (uniformBatchShader != this || !IsProgramBound(*this)) Bind();
        return true;
    }

    bool Shader::PrepareUniform(const i32 location, const UniformValueCache::Kind kind, const void* value, const size_t bytes) const
    {
        if (_id == 0 || location < 0) return false;
        if (materialUniformWriter == this) TrackMaterialUniform(location, kind);
        else if (location >= _firstMaterialUniform && location <= _lastMaterialUniform) ReleaseMaterialUniform(location);
        if (cachedUniformWriter == this)
        {
            RefreshUniformCache();
            if (!_uniformValues.Update(location, kind, value, bytes)) return false;
        }
        else
        {
            _uniformValues.Invalidate(location);
        }
        return PrepareUniform(location);
    }

    void Shader::TrackMaterialUniform(const i32 location, const UniformValueCache::Kind kind) const
    {
        const auto index = static_cast<size_t>(location);
        if (index >= _materialUniformIndices.size()) _materialUniformIndices.resize(index + 1, -1);
        auto& entry = _materialUniformIndices[index];
        if (entry < 0)
        {
            MaterialUniform uniform{location, kind, _materialUse};
            if (kind == UniformValueCache::Kind::Int)
            {
                std::array<i32, 16> values{};
                glGetUniformiv(_id, location, values.data());
                uniform.IntDefault = values[0];
            }
            else
            {
                glGetUniformfv(_id, location, uniform.FloatDefault.data());
            }
            _firstMaterialUniform = std::min(location, _firstMaterialUniform);
            _lastMaterialUniform = std::max(location, _lastMaterialUniform);
            _materialUniforms.push_back(uniform);
            entry = static_cast<i32>(_materialUniforms.size() - 1);
        }
        else
        {
            _materialUniforms[entry].LastUse = _materialUse;
        }
    }

    void Shader::ReleaseMaterialUniform(const i32 location) const
    {
        const auto entry = _materialUniformIndices[location];
        if (entry >= 0) _materialUniforms[entry].LastUse = 0;
    }

    void Shader::RestoreUnusedMaterialUniforms() const
    {
        using Kind = UniformValueCache::Kind;
        for (auto& uniform : _materialUniforms)
        {
            if (uniform.LastUse == 0 || uniform.LastUse == _materialUse) continue;
            const auto& values = uniform.FloatDefault;
            switch (uniform.Kind)
            {
            case Kind::Int: SetInt(uniform.Location, uniform.IntDefault); break;
            case Kind::Float: SetFloat(uniform.Location, values[0]); break;
            case Kind::Vector3: SetVector3(uniform.Location, {values[0], values[1], values[2]}); break;
            case Kind::Color: SetLinearColor(uniform.Location, {values[0], values[1], values[2], values[3]}); break;
            case Kind::Matrix4: SetMatrix4f(uniform.Location, glm::make_mat4(values.data())); break;
            case Kind::Unknown: break;
            }
            uniform.LastUse = 0;
        }
    }

    void Shader::Delete() const
    {
        _meshInstancedVariant.reset();
        _meshInstancingChecked = false;
        _lightingOnlyVariant.reset();
        _lightingOnlyChecked = false;
        if (_id != 0) glDeleteProgram(_id);
        _id = 0;
        _programRevision = 0;
        _locations.clear();
        _uniformValues.Clear();
        _firstMaterialUniform = std::numeric_limits<i32>::max();
        _lastMaterialUniform = -1;
        _materialUniformIndices.clear();
        _materialUniforms.clear();
        if (boundShader == this) boundShader = nullptr;
        _uniformNamesByType.clear();
    }

    i32 Shader::GetLocation(const std::string& name) const
    {
        if (_id == 0) return -1;
        const auto found = _locations.find(name);
        if (found != _locations.end()) return found->second;
        const auto location = glGetUniformLocation(_id, name.c_str());
        _locations.emplace(name, location); // Cache inactive uniforms (-1) too.
        return location;
    }

    void Shader::SetInt(const std::string& name, const i32 value) const
    {
        SetInt(GetLocation(name), value);
    }

    void Shader::SetFloat(const std::string& name, const f32 value) const
    {
        SetFloat(GetLocation(name), value);
    }

    void Shader::SetVector3(const std::string& name, const math::Vector3& value) const
    {
        SetVector3(GetLocation(name), value);
    }

    void Shader::SetColor(const std::string& name, const Color& value) const
    {
        const auto location = GetLocation(name);
        if (location < 0) return;
        SetLinearColor(location, value.ToLinear());
    }

    void Shader::SetMatrix4f(const std::string& name, glm::mat4 value) const
    {
        SetMatrix4f(GetLocation(name), value);
    }

    void Shader::SetInt(const i32 location, const i32 value) const
    {
        if (!PrepareUniform(location, UniformValueCache::Kind::Int, &value, sizeof(value))) return;
        glUniform1i(location, value);
        profiling::RecordUniformUpload();
    }

    void Shader::SetFloat(const i32 location, const f32 value) const
    {
        if (!PrepareUniform(location, UniformValueCache::Kind::Float, &value, sizeof(value))) return;
        glUniform1f(location, value);
        profiling::RecordUniformUpload();
    }

    void Shader::SetVector3(const i32 location, const math::Vector3& value) const
    {
        const f32 components[] = {value.x, value.y, value.z};
        if (!PrepareUniform(location, UniformValueCache::Kind::Vector3, components, sizeof(components))) return;
        glUniform3f(location, value.x, value.y, value.z);
        profiling::RecordUniformUpload();
    }

    void Shader::SetLinearColor(const i32 location, const Color& value) const
    {
        const f32 components[] = {value.r, value.g, value.b, value.a};
        if (!PrepareUniform(location, UniformValueCache::Kind::Color, components, sizeof(components))) return;
        glUniform4f(location, value.r, value.g, value.b, value.a);
        profiling::RecordUniformUpload();
    }

    void Shader::SetMatrix4f(const i32 location, const glm::mat4& value) const
    {
        if (!PrepareUniform(location)) return;
        if (materialUniformWriter == this) TrackMaterialUniform(location, UniformValueCache::Kind::Matrix4);
        else if (location >= _firstMaterialUniform && location <= _lastMaterialUniform) ReleaseMaterialUniform(location);
        _uniformValues.Invalidate(location);
        glUniformMatrix4fv(location, 1, GL_FALSE, value_ptr(value));
        profiling::RecordUniformUpload();
    }

    void Shader::SetViewMatrices(const glm::mat4& projectionMatrix, const glm::mat4& viewMatrix, const glm::mat4& modelMatrix) const
    {
        UniformBatch uniforms(*this);
        {
            profiling::UniformPhaseScope phase(profiling::UniformPhase::Camera);
            SetMatrix4f("_Projection", projectionMatrix);
            SetMatrix4f("_View", viewMatrix);
        }
        {
            profiling::UniformPhaseScope phase(profiling::UniformPhase::Object);
            SetMatrix4f("_Model", modelMatrix);
        }
    }

    const std::vector<std::string>& Shader::GetUniformNamesByType(const u32 uniformType) const
    {
        static const std::vector<std::string> empty;
        const auto found = _uniformNamesByType.find(uniformType);
        return found == _uniformNamesByType.end() ? empty : found->second;
    }

    void Shader::CacheUniformNames()
    {
        _locations.clear();
        _uniformNamesByType.clear();
        i32 uniformCount = 0;
        i32 maxNameLength = 0;
        glGetProgramiv(_id, GL_ACTIVE_UNIFORMS, &uniformCount);
        glGetProgramiv(_id, GL_ACTIVE_UNIFORM_MAX_LENGTH, &maxNameLength);
        std::vector<GLchar> uniformNameBuffer(std::max(maxNameLength, 1));
        for (i32 i = 0; i < uniformCount; i++)
        {
            GLsizei uniformNameLength = 0;
            i32 uniformSize = 0;
            GLenum activeUniformType = 0;
            glGetActiveUniform(
                _id,
                static_cast<u32>(i),
                static_cast<i32>(uniformNameBuffer.size()),
                &uniformNameLength,
                &uniformSize,
                &activeUniformType,
                uniformNameBuffer.data());

            if (uniformNameLength <= 0) continue;

            auto uniformName = std::string(uniformNameBuffer.data(), uniformNameLength);
            const auto arraySuffixPosition = uniformName.find("[0]");
            if (arraySuffixPosition != std::string::npos)
            {
                uniformName = uniformName.substr(0, arraySuffixPosition);
            }

            _uniformNamesByType[activeUniformType].push_back(std::move(uniformName));
        }
    }

    Shader Shader::CreateInstanceFrom(const Shader& source)
    {
        Shader instance;
        instance._vertexSource = source._vertexSource;
        instance._fragmentSource = source._fragmentSource;
        instance._meshInstancedVertexSource = source._meshInstancedVertexSource;
        instance._blendMode = source._blendMode;
        instance._supportsLightingOnly = source._supportsLightingOnly;
        instance.PostLoad();
        
        return instance;
    }
}

