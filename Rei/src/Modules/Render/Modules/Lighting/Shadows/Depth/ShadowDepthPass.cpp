#include "pch.h"
#include "ShadowDepthPass.h"
#include "Common/Profiling/ProfileMarkers.h"
#include "ShadowCasterList.h"
#include "Modules/Render/Material/Material.h"
#include "Modules/Render/Mesh/Mesh.h"
#include "Modules/Render/Shaders/Shader.h"
#include "Modules/Render/Shaders/ShaderUtility.h"

namespace
{
    constexpr f32 DEPTH_SLOPE_FACTOR = 1.5f;

    class ShadowRasterScope
    {
    public:
        ShadowRasterScope(const u32 framebuffer, const i32 resolution, const u32 program, const bool clampDepth)
            : _depthTest(glIsEnabled(GL_DEPTH_TEST)), _polygonOffset(glIsEnabled(GL_POLYGON_OFFSET_FILL)),
              _depthClamp(glIsEnabled(GL_DEPTH_CLAMP) == GL_TRUE), _restoreDepthClamp(_depthClamp != clampDepth)
        {
            glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &_framebuffer);
            glGetIntegerv(GL_VIEWPORT, _viewport);
            glGetBooleanv(GL_DEPTH_WRITEMASK, &_depthWrite);
            glGetFloatv(GL_POLYGON_OFFSET_FACTOR, &_offsetFactor);
            glGetFloatv(GL_POLYGON_OFFSET_UNITS, &_offsetUnits);

            glEnable(GL_DEPTH_TEST);
            if (_restoreDepthClamp) SetDepthClamp(clampDepth);
            glDepthMask(GL_TRUE);
            glPolygonMode(GL_FRONT_AND_BACK, GL_FILL);
            glEnable(GL_POLYGON_OFFSET_FILL);
            glPolygonOffset(DEPTH_SLOPE_FACTOR, 0.0f);
            glBindFramebuffer(GL_DRAW_FRAMEBUFFER, framebuffer);
            glViewport(0, 0, resolution, resolution);
            glUseProgram(program);
        }

        ~ShadowRasterScope()
        {
            glPolygonOffset(_offsetFactor, _offsetUnits);
            if (!_polygonOffset) glDisable(GL_POLYGON_OFFSET_FILL);
            glBindFramebuffer(GL_DRAW_FRAMEBUFFER, _framebuffer);
            glViewport(_viewport[0], _viewport[1], _viewport[2], _viewport[3]);
            if (!_depthTest) glDisable(GL_DEPTH_TEST);
            if (_restoreDepthClamp) SetDepthClamp(_depthClamp);
            glDepthMask(_depthWrite);
            glUseProgram(0);
            rei::render::Shader::InvalidateProgramBinding();
        }

        ShadowRasterScope(const ShadowRasterScope&) = delete;
        ShadowRasterScope& operator=(const ShadowRasterScope&) = delete;

    private:
        static void SetDepthClamp(const bool enabled)
        {
            if (enabled) glEnable(GL_DEPTH_CLAMP);
            else glDisable(GL_DEPTH_CLAMP);
        }

        i32 _framebuffer;
        i32 _viewport[4];
        GLboolean _depthTest;
        GLboolean _polygonOffset;
        bool _depthClamp;
        bool _restoreDepthClamp;
        GLboolean _depthWrite;
        f32 _offsetFactor;
        f32 _offsetUnits;
    };

    constexpr auto DEPTH_VERTEX = R"(#version 330 core
        layout(location = 0) in vec3 position;
        uniform mat4 modelToLightClip;

        void main()
        {
            gl_Position = modelToLightClip * vec4(position, 1.0);
        }
    )";

    constexpr auto INSTANCED_DEPTH_VERTEX = R"(#version 330 core
        layout(location = 0) in vec3 position;
        layout(location = 3) in mat4 modelToLightClip;

        void main()
        {
            gl_Position = modelToLightClip * vec4(position, 1.0);
        }
    )";

    constexpr auto DEPTH_FRAGMENT = R"(#version 330 core
        void main() {}
    )";

}

void rei::render::ShadowDepthPass::SetResolution(const i32 resolution)
{
    if (_resolution == resolution) return;
    Dispose();
    _resolution = resolution;
}

bool rei::render::ShadowDepthPass::Initialize()
{
    if (_framebuffer != 0) return true;

    _program = ShaderUtility{}.CreateShaderProgram(DEPTH_VERTEX, DEPTH_FRAGMENT);
    if (_program == 0) return false;
    _modelToLightClipLocation = glGetUniformLocation(_program, "modelToLightClip");
    _instancedProgram = ShaderUtility{}.CreateShaderProgram(INSTANCED_DEPTH_VERTEX, DEPTH_FRAGMENT);

    i32 previousTexture;
    glGetIntegerv(GL_TEXTURE_BINDING_2D_ARRAY, &previousTexture);
    glGenTextures(1, &_texture);
    glBindTexture(GL_TEXTURE_2D_ARRAY, _texture);
    glTexImage3D(GL_TEXTURE_2D_ARRAY, 0, GL_DEPTH_COMPONENT24, _resolution, _resolution, _layerCapacity, 0, GL_DEPTH_COMPONENT, GL_UNSIGNED_INT, nullptr);
    glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glBindTexture(GL_TEXTURE_2D_ARRAY, previousTexture);

    i32 previousDrawFramebuffer;
    i32 previousReadFramebuffer;
    glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &previousDrawFramebuffer);
    glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING, &previousReadFramebuffer);
    glGenFramebuffers(1, &_framebuffer);
    glBindFramebuffer(GL_FRAMEBUFFER, _framebuffer);
    glFramebufferTextureLayer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, _texture, 0, 0);
    glDrawBuffer(GL_NONE);
    glReadBuffer(GL_NONE);
    const auto status = glCheckFramebufferStatus(GL_FRAMEBUFFER);
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, previousDrawFramebuffer);
    glBindFramebuffer(GL_READ_FRAMEBUFFER, previousReadFramebuffer);
    if (status == GL_FRAMEBUFFER_COMPLETE)
    {
        glGenSamplers(1, &_comparisonSampler);
        glSamplerParameteri(_comparisonSampler, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glSamplerParameteri(_comparisonSampler, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glSamplerParameteri(_comparisonSampler, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glSamplerParameteri(_comparisonSampler, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        glSamplerParameteri(_comparisonSampler, GL_TEXTURE_COMPARE_MODE, GL_COMPARE_REF_TO_TEXTURE);
        glSamplerParameteri(_comparisonSampler, GL_TEXTURE_COMPARE_FUNC, GL_LEQUAL);
        return true;
    }

    LOG_ERROR("Shadow depth framebuffer is incomplete ({})", status)
    Dispose();
    return false;
}

bool rei::render::ShadowDepthPass::Render(const std::span<const ShadowProjection> layers, const std::span<const ShadowCaster> casters, const std::span<LayerProfile> layerProfiles, const u64 drawCounter)
{
    if (layers.empty() || layers.size() > static_cast<size_t>(_layerCapacity) || !Initialize()) return false;

    const ShadowRasterScope rasterScope(_framebuffer, _resolution, _program, _depthMode == DepthMode::Clamp);
    for (i32 layer = 0; layer < static_cast<i32>(layers.size()); ++layer)
    {
        if (static_cast<size_t>(layer) < layerProfiles.size())
        {
            auto& profile = layerProfiles[layer];
            REI_PROFILE_SCOPE(profile.Marker, profile.Timer);
            const auto result = RenderLayer(layer, layers[layer], casters);
            profiling::Count(profile.CasterSubmissions, result.CasterSubmissions);
            profiling::Count(profile.MeshDraws, result.Draws);
        }
        else
        {
            const auto result = RenderLayer(layer, layers[layer], casters);
            if (drawCounter != 0) profiling::Count(drawCounter, result.Draws);
        }
    }
    return true;
}

rei::render::ShadowDepthPass::LayerResult rei::render::ShadowDepthPass::RenderLayer(const i32 layerIndex, const ShadowProjection& projection, const std::span<const ShadowCaster> casters)
{
    glFramebufferTextureLayer(GL_DRAW_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, _texture, 0, layerIndex);
    constexpr f32 emptyDepth = 1.0f;
    glClearBufferfv(GL_DEPTH, 0, &emptyDepth);
    const auto culled = BuildBatches(projection, casters);
    const auto draws = DrawBatches();
    const auto totalDraws = draws + DrawCutouts();
    _batches.Clear();
    _cutouts.clear();
    profiling::Count(profiling::markers::SHADOW_MESH_DRAWS.Id, totalDraws);

    const auto submitted = casters.size() - culled;
    profiling::Count(profiling::markers::SHADOW_CASTER_SUBMISSIONS.Id, submitted);
    if (culled > 0) profiling::Count(profiling::markers::SHADOW_CULLED_CASTERS.Id, culled);
    return {submitted, totalDraws};
}

u64 rei::render::ShadowDepthPass::BuildBatches(const ShadowProjection& projection, const std::span<const ShadowCaster> casters)
{
    REI_PROFILE_SCOPE(profiling::markers::SHADOW_MESH_BATCHING.Id);
    u64 culled = 0;
    u64 instances = 0;
    const auto nearPlane = _depthMode == DepthMode::Clamp ? math::ClipNearPlane::Ignore : math::ClipNearPlane::Test;
    for (const auto& caster : casters)
    {
        const auto modelToLightClip = projection.WorldToLightClip * caster.ModelMatrix;
        const auto& bounds = caster.LocalBounds.get();
        const auto& contour = projection.CasterContour;
        if (!math::IntersectsClipVolume(bounds, modelToLightClip, nearPlane, projection.OrthographicCasterBounds)
            || (!contour.IsEmpty() && !contour.Intersects(bounds, modelToLightClip)))
        {
            ++culled;
            continue;
        }
        if (caster.CutoutMaterial) _cutouts.push_back({caster, modelToLightClip});
        else for (const auto& mesh : caster.Meshes) _batches.Add(mesh, modelToLightClip);
        instances += caster.Meshes.size();
    }
    profiling::Count(profiling::markers::SHADOW_MESH_INSTANCES.Id, instances);
    return culled;
}

u64 rei::render::ShadowDepthPass::DrawBatches() const
{
    REI_PROFILE_SCOPE(profiling::markers::SHADOW_MESH_SUBMIT.Id);
    u32 program = 0;
    u64 draws = 0;
    for (size_t index = 0; index < _batches.Size(); ++index)
    {
        const auto batch = _batches.Get(index);
        const bool instanced = _instancedProgram != 0 && batch.Transforms.size() > 1;
        const auto nextProgram = instanced ? _instancedProgram : _program;
        if (program != nextProgram)
        {
            program = nextProgram;
            glUseProgram(program);
        }
        if (instanced)
        {
            batch.Geometry.UploadInstances(batch.Transforms);
            batch.Geometry.RenderUploadedInstances(0, batch.Transforms.size());
            ++draws;
        }
        else
        {
            for (const auto& matrix : batch.Transforms)
            {
                glUniformMatrix4fv(_modelToLightClipLocation, 1, GL_FALSE, &matrix[0][0]);
                batch.Geometry.Render();
                ++draws;
            }
        }
    }
    return draws;
}

u64 rei::render::ShadowDepthPass::DrawCutouts()
{
    if (_cutouts.empty()) return 0;

    if (!_cutoutShader.IsLoaded())
        _cutoutShader = GetAssetManager().GetOptionalById<Shader>(REI_SHADER_SHADOW_CUTOUT_ASSET_ID);
    const auto* shader = _cutoutShader.Get();
    if (shader == nullptr) return 0;

    REI_PROFILE_SCOPE(profiling::markers::SHADOW_MESH_SUBMIT.Id);
    Shader::InvalidateProgramBinding();

    u64 draws = 0;
    for (const auto& [projectedCaster, modelToLightClip] : _cutouts)
    {
        const auto& caster = projectedCaster.get();
        caster.CutoutMaterial->get().Use(*shader);
        shader->SetMatrix4f("_ModelToLightClip", modelToLightClip);
        for (const auto& mesh : caster.Meshes) mesh.Render();
        draws += caster.Meshes.size();
    }
    return draws;
}

void rei::render::ShadowDepthPass::Bind(const i32 unit)
{
    _boundUnit = unit;
    i32 activeUnit;
    glGetIntegerv(GL_ACTIVE_TEXTURE, &activeUnit);
    glActiveTexture(GL_TEXTURE0 + unit);
    glGetIntegerv(GL_TEXTURE_BINDING_2D_ARRAY, &_previousTexture);
    glGetIntegeri_v(GL_SAMPLER_BINDING, unit, &_previousSampler);
    glBindTexture(GL_TEXTURE_2D_ARRAY, _texture);
    glBindSampler(unit, _comparisonSampler);
    glActiveTexture(activeUnit);
}

void rei::render::ShadowDepthPass::Unbind()
{
    if (_boundUnit < 0) return;

    i32 activeUnit;
    glGetIntegerv(GL_ACTIVE_TEXTURE, &activeUnit);
    glActiveTexture(GL_TEXTURE0 + _boundUnit);
    glBindTexture(GL_TEXTURE_2D_ARRAY, _previousTexture);
    glBindSampler(_boundUnit, _previousSampler);
    glActiveTexture(activeUnit);
    _boundUnit = -1;
}

void rei::render::ShadowDepthPass::Dispose()
{
    Unbind();
    _cutoutShader = assets::AssetRef<Shader>{};
    glDeleteFramebuffers(1, &_framebuffer);
    glDeleteTextures(1, &_texture);
    glDeleteProgram(_program);
    glDeleteProgram(_instancedProgram);
    _instancedProgram = 0;
    glDeleteSamplers(1, &_comparisonSampler);
    _framebuffer = _texture = _program = _comparisonSampler = 0;
}
