#include "pch.h"
#include "PostProcessingModule.h"

#include "glad/glad.h"
#include "Modules/Render/Material/Material.h"

rei::render::PostProcessingModule::PostProcessingModule(const std::shared_ptr<CameraModule>& cameraModule): _cameraModule(cameraModule)
{
}

void rei::render::PostProcessingModule::Setup()
{
    _activeShader = nullptr;
    _overlayOutput = {GetAssetManager().GetById<Material>(REI_OVERLAY_TEXTURE_MATERIAL_ID), {}};
    _grayscaleOutput = {GetAssetManager().GetById<Material>(REI_OVERLAY_GRAYSCALE_MATERIAL_ID), {}};
    _inversionOutput = {GetAssetManager().GetById<Material>(REI_OVERLAY_INVERSION_MATERIAL_ID), {}};
    _fxaaShader = GetAssetManager().GetOptionalById<Shader>(REI_SHADER_FXAA_ASSET_ID);
}

void rei::render::PostProcessingModule::OnBeforeRender(const RendererSettings& settings)
{
    if (!_cameraModule || _cameraModule->GetCamera().IsNull()) return;

    const auto& camera = _cameraModule->GetCamera().Get();
    const auto mode = camera.GetRenderMode();
    auto& output = GetOutput(mode);
    if (!output.Material.IsLoaded()) return;

    const auto& shader = output.Material->GetShader();
    _activeShader = &(mode == LightingOnly ? shader.GetLightingOnlyVariant() : shader);
    UpdateUniforms(*_activeShader, settings, output.Uniforms);
    _fxaaEnabled = settings.IsFxaaEnabled() && UsesSceneAntiAliasing(mode) && _fxaaShader.IsLoaded();
}

void rei::render::PostProcessingModule::Render(const FrameBuffer& frameBuffer)
{
    if (_activeShader == nullptr) return;

    const auto& outputShader = *_activeShader;
    if (_fxaaEnabled && _cameraModule->GetWidth() > 0 && _cameraModule->GetHeight() > 0)
    {
        RenderFxaa(outputShader, frameBuffer, _cameraModule->GetWidth(), _cameraModule->GetHeight());
        return;
    }
    DrawTexture(outputShader, frameBuffer.GetColorTexture());
}

void rei::render::PostProcessingModule::OnAfterRender()
{
    _activeShader = nullptr;
    _fxaaEnabled = false;
}

rei::render::PostProcessingModule::OutputState& rei::render::PostProcessingModule::GetOutput(const RenderMode renderMode)
{
    if (renderMode == Grayscale) return _grayscaleOutput;
    if (renderMode == Inversion) return _inversionOutput;
    return _overlayOutput;
}

void rei::render::PostProcessingModule::UpdateUniforms(const Shader& shader, const RendererSettings& settings, UniformState& state)
{
    const f32 exposureEV = settings.GetExposure();
    const ToneMappingMode toneMapping = settings.GetToneMapping();

    const u64 revision = shader.GetProgramRevision();
    if (state.ProgramRevision != revision || state.ExposureEV != exposureEV)
    {
        shader.SetFloat("_ExposureMultiplier", std::exp2(exposureEV));
        state.ExposureEV = exposureEV;
    }
    if (state.ProgramRevision != revision || state.ToneMapping != toneMapping)
    {
        shader.SetInt("_ToneMapping", static_cast<i32>(toneMapping));
        state.ToneMapping = toneMapping;
    }
    state.ProgramRevision = revision;
}

void rei::render::PostProcessingModule::RenderFxaa(const Shader& outputShader, const FrameBuffer& frameBuffer, const i32 width, const i32 height)
{
    i32 drawFramebuffer = 0, readFramebuffer = 0;
    glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &drawFramebuffer);
    glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING, &readFramebuffer);
    if (!_fxaaInput) _fxaaInput.emplace(0, 0, FrameBufferFormat::Srgb8, FrameBufferUsage::PostProcessInput);
    _fxaaInput->EnableBuffer(width, height);

    const auto blendEnabled = glIsEnabled(GL_BLEND);
    if (blendEnabled) glDisable(GL_BLEND);
    DrawTexture(outputShader, frameBuffer.GetColorTexture());
    if (blendEnabled) glEnable(GL_BLEND);

    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, drawFramebuffer);
    glBindFramebuffer(GL_READ_FRAMEBUFFER, readFramebuffer);

    REI_PROFILE_SCOPE(profiling::markers::FXAA.Id, _gpuFxaa);
    DrawTexture(*_fxaaShader.Get(), _fxaaInput->GetColorTexture());
}

void rei::render::PostProcessingModule::DrawTexture(const Shader& shader, const u32 texture) const
{
    shader.Use();
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, texture);
    _quadVertexData.Render();
}
