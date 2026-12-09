#include "pch.h"
#include "Common/Profiling/ProfileMarkers.h"
#include "DefaultRenderScenario.h"

#include <limits>
#include <ranges>

#include "FrameBuffer.h"
#include "Engine/Engine.h"
#include "glad/glad.h"

#include "Modules/Render/Shaders/Shader.h"

namespace
{
    void SetBackgroundColor(const rei::render::Color& color, const bool neutral = false)
    {
        auto linear = color.ToLinear();
        if (neutral)
        {
            const auto luminance = 0.2126f * linear.r + 0.7152f * linear.g + 0.0722f * linear.b;
            linear.r = linear.g = linear.b = luminance;
        }
        glClearColor(linear.r, linear.g, linear.b, linear.a);
    }

    void ClearRenderTarget()
    {
        glStencilMask(0xFF);
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT | GL_STENCIL_BUFFER_BIT);
        glStencilMask(0x00);
    }

    void ClearScreen()
    {
        glBindFramebuffer(GL_FRAMEBUFFER, 0);
        ClearRenderTarget();
    }
}

rei::render::DefaultRenderScenario::DefaultRenderScenario(
    GLFWwindow* target,
    const std::vector<std::unique_ptr<CustomRenderModule>>& customRenderModules)
    : BaseRenderScenario(target),
      _customRenderModules(customRenderModules),
      _cameraModule(std::make_shared<CameraModule>()),
      _gizmos(std::make_shared<Gizmos>(_cameraModule)),
      _bvh(std::make_shared<BVHRenderModule>(_gizmos)),
      _lighting(std::make_shared<LightingRenderModule>(_cameraModule)),
      _geometry(*_cameraModule, *_lighting, _modelMatrices),
      _outline(std::make_shared<OutlineRenderModule>(_cameraModule)),
      _postProcessingModule(std::make_shared<PostProcessingModule>(_cameraModule)),
      _gridRenderModule(std::make_shared<GridRenderModule>(_cameraModule, _gizmos)),
      _debugOverlayModule(std::make_shared<DebugOverlayModule>()),
      _uiRenderModule(std::make_shared<UIRenderModule>(_cameraModule))
{
    Services::GetInstance()->SetGizmos(_gizmos);
}

bool rei::render::DefaultRenderScenario::RequestFrameCapture(const FrameCaptureCallback& callback)
{
    return _frameCapture.Request(callback);
}

void rei::render::DefaultRenderScenario::Setup()
{
    // Shaders output linear RGB. sRGB attachments encode writes and blend in linear space.
    glEnable(GL_FRAMEBUFFER_SRGB);
    glEnable(GL_DEPTH_TEST);

    glEnable(GL_STENCIL_TEST);
    glStencilOp(GL_KEEP, GL_REPLACE, GL_REPLACE);

    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);

    _depthMaterial = GetAssetManager().GetById<Material>(REI_DEPTH_MATERIAL_ID);

    _gizmos->Setup();
    _outline->Setup();
    _postProcessingModule->Setup();
    _gridRenderModule->Setup();
    _debugOverlayModule->Setup(_target);
    _uiRenderModule->Setup();

    for (const auto& customRenderModule : _customRenderModules)
    {
        customRenderModule->Setup();
    }
}

void rei::render::DefaultRenderScenario::OnBeforeRender(const RendererSettings& settings)
{
    _msaaSamples = settings.GetMsaaSamples();
    _cameraModule->OnBeforeRender();
    _lighting->OnBeforeRender(settings);
    _postProcessingModule->OnBeforeRender(settings);
}

void rei::render::DefaultRenderScenario::Render()
{
    REI_PROFILE_SCOPE(profiling::markers::SCENE.Id, _gpuScene, [](f32 ms) noexcept { GetDiagnostics().SetRenderCpuTime(ms); });

    RenderScene(_camera.Get().GetRenderMode());
}

void rei::render::DefaultRenderScenario::OnAfterRender()
{
    _postProcessingModule->OnAfterRender();
    _lighting->OnAfterRender();

    _debugOverlayModule->Render();
    _frameCapture.Capture(_target, GL_BACK);
    PresentFrame();
}

void rei::render::DefaultRenderScenario::RenderScene(const RenderMode mode)
{
    switch (mode)
    {
        case RenderMode::WireframeLines:
        case RenderMode::WireframePoints:
            RenderInWireframeMode(mode);
            break;
        case RenderMode::SpotLightDepth:
        case RenderMode::SpotLightShadowMask:
            RenderSpotLightPreview(mode);
            break;
        case RenderMode::Depth:
            RenderInDepthMode();
            break;
        case RenderMode::CameraDepth:
        case RenderMode::CameraNormals:
            RenderCameraBuffers(mode);
            break;
        default:
            RenderShadowedScene(mode);
            break;
    }
}

void rei::render::DefaultRenderScenario::RenderWithoutCamera()
{
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    Clear();
    _frameCapture.Capture(_target, GL_FRONT);
}

void rei::render::DefaultRenderScenario::RenderShadowedScene(const RenderMode mode)
{
    glPolygonMode(GL_FRONT_AND_BACK, GL_FILL);

    _outline->RenderPass();
    {
        const FrameModelMatrices::Scope matrices(_modelMatrices);
        const auto meshes = _frameMeshes.Collect(_modelMatrices);
        _lighting->RenderShadowMaps(meshes);
        RenderHdrScene(meshes, mode);
        _frameMeshes.Clear();
    }
    RenderSceneHelpers();
    if (const auto samples = _mainFrameBuffer.GetSampleCount(); samples > 0)
    {
        REI_PROFILE_SCOPE(profiling::markers::MSAA_RESOLVE.Id, _gpuMsaaResolve);
        profiling::Count(profiling::markers::MSAA_SAMPLE_COUNT.Id, samples);
        _mainFrameBuffer.ResolveColor();
    }
    RenderToScreen(mode);
}

void rei::render::DefaultRenderScenario::RenderHdrScene(const std::span<const FrameMesh> meshes, const RenderMode mode)
{
    const auto samples = UsesSceneAntiAliasing(mode) ? _msaaSamples : 0;
    _mainFrameBuffer.EnableBuffer(_cameraModule->GetWidth(), _cameraModule->GetHeight(), samples);
    SetBackgroundColor(_cameraModule->GetBackgroundColor(), mode == LightingOnly);
    ClearRenderTarget();

    if (GetEngine().IsEditor())
    {
        REI_PROFILE_SCOPE(profiling::markers::HELPERS.Id);
        _gridRenderModule->DrawGrids();
    }

    REI_PROFILE_SCOPE(profiling::markers::GEOMETRY.Id, _gpuGeometry);
    if (mode == RenderMode::DirectionalShadowCascades)
        RenderDirectionalCascadePreview(meshes);
    else
        _geometry.RenderScene(meshes, (std::numeric_limits<i32>::lowest)(), SORTING_ORDER_POST_PROCESSING - 1, mode == LightingOnly);

    if (mode == LightingOnly)
    {
        REI_PROFILE_SCOPE(profiling::markers::OVERLAY_GEOMETRY.Id, _gpuOverlayGeometry);
        _geometry.RenderScene(meshes, SORTING_ORDER_POST_PROCESSING + 1, SORTING_ORDER_MAX_VALUE, true);
    }
}

void rei::render::DefaultRenderScenario::RenderDirectionalCascadePreview(const std::span<const FrameMesh> meshes)
{
    if (!_directionalCascadeMaterial.IsLoaded())
    {
        const auto shader = GetAssetManager().GetOptionalById<Shader>(REI_SHADER_DIRECTIONAL_CASCADES_ASSET_ID);
        if (!shader.IsLoaded())
        {
            _geometry.RenderScene(meshes, (std::numeric_limits<i32>::lowest)(), SORTING_ORDER_POST_PROCESSING - 1);
            return;
        }
        _directionalCascadeMaterial = GetAssetManager().CreateAsset<Material>(shader);
    }
    _geometry.RenderSceneWithOverrideMaterial(meshes, *_directionalCascadeMaterial.Get(),
        (std::numeric_limits<i32>::lowest)(), SORTING_ORDER_POST_PROCESSING - 1);
}

void rei::render::DefaultRenderScenario::RenderSceneHelpers()
{
    REI_PROFILE_SCOPE(profiling::markers::HELPERS.Id);
    const RenderContext context{_cameraModule->GetWidth(), _cameraModule->GetHeight()};
    for (const auto& customRenderModule : _customRenderModules)
    {
        customRenderModule->Render(context);
        // Custom modules may bypass Shader setters and bind programs directly.
        Shader::InvalidateProgramBinding();
    }

    _gizmos->Render(GetEngine().IsEditor());
    if (_cameraModule->GetCamera().Get().GetRenderMode() == BVH)
    {
        _bvh->Render();
    }
}

void rei::render::DefaultRenderScenario::RenderToScreen(const RenderMode mode) const
{
    ClearScreen();
    {
        REI_PROFILE_SCOPE(profiling::markers::OUTPUT.Id, _gpuOutput);
        _postProcessingModule->Render(_mainFrameBuffer);
    }
    _outline->RenderOutlineFrame();
    if (mode == LightingOnly) _uiRenderModule->Render();
    else RenderUiAndOverlayGeometry();
}

void rei::render::DefaultRenderScenario::RenderSceneGeometry() const
{
    REI_PROFILE_SCOPE(profiling::markers::GEOMETRY.Id, _gpuGeometry);

    _geometry.Render((std::numeric_limits<i32>::lowest)(), SORTING_ORDER_POST_PROCESSING - 1);
}

void rei::render::DefaultRenderScenario::RenderUiAndOverlayGeometry() const
{
    _uiRenderModule->Render();

    REI_PROFILE_SCOPE(profiling::markers::OVERLAY_GEOMETRY.Id, _gpuOverlayGeometry);
    _geometry.Render(SORTING_ORDER_POST_PROCESSING + 1, SORTING_ORDER_MAX_VALUE);
}

void rei::render::DefaultRenderScenario::RenderInWireframeMode(const RenderMode mode) const
{
    glPolygonMode(GL_FRONT_AND_BACK, mode == WireframeLines ? GL_LINE : GL_POINT);
    SetBackgroundColor(_cameraModule->GetBackgroundColor());
    ClearScreen();

    RenderSceneGeometry();
    RenderUiAndOverlayGeometry();
}

void rei::render::DefaultRenderScenario::RenderInDepthMode() const
{
    glPolygonMode(GL_FRONT_AND_BACK, GL_FILL);
    _outline->RenderPass();
    SetBackgroundColor(Color::Clear());
    ClearScreen();

    _geometry.RenderWithOverrideMaterial(_depthMaterial);
    _outline->RenderOutlineFrame();
    _uiRenderModule->Render();
}

void rei::render::DefaultRenderScenario::RenderCameraBuffers(const RenderMode mode)
{
    glPolygonMode(GL_FRONT_AND_BACK, GL_FILL);
    const FrameModelMatrices::Scope matrices(_modelMatrices);
    const auto meshes = _frameMeshes.Collect(_modelMatrices);
    const bool rendered = _depthNormals.Render(meshes, *_cameraModule);
    _frameMeshes.Clear();

    SetBackgroundColor(Color(0, 0, 0, 1));
    ClearScreen();
    glViewport(0, 0, _cameraModule->GetWidth(), _cameraModule->GetHeight());
    if (!rendered) return;

    const bool normals = mode == CameraNormals;
    const auto texture = normals ? _depthNormals.GetNormalTexture() : _depthNormals.GetDepthTexture();
    _depthNormalsPreview.Render(texture, _cameraModule->GetProjectionMatrix(), normals);
}

void rei::render::DefaultRenderScenario::RenderSpotLightPreview(const RenderMode mode)
{
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    constexpr f32 background[] = {0.025f, 0.025f, 0.025f, 1.0f};
    glClearBufferfv(GL_COLOR, 0, background);
    _lighting->RenderSpotLightPreview(mode, _frameMeshes.Collect(_modelMatrices));
    _frameMeshes.Clear();
}

void rei::render::DefaultRenderScenario::Dispose()
{
    _lighting->Dispose();
    _depthNormals.Dispose();
    _gpuScene.Dispose();
    _gpuGeometry.Dispose();
    _gpuOverlayGeometry.Dispose();
    _gpuOutput.Dispose();
    _gpuMsaaResolve.Dispose();
    for (const auto& customRenderModule : std::views::reverse(_customRenderModules))
    {
        customRenderModule->Dispose();
    }

    _frameCapture.Close();
    _debugOverlayModule->Dispose();
    Services::GetInstance()->ReleaseGizmos(_gizmos);
}
