#include "pch.h"
#include "Common/Profiling/ProfileMarkers.h"
#include "Modules/Render/RenderTransform.h"
#include "DefaultRenderScenario.h"

#include <algorithm>
#include <cstddef>
#include <ranges>
#include <utility>
#include <vector>

#include "FrameBuffer.h"
#include "Common/Time/Stopwatch.h"
#include "Engine/Engine.h"
#include "glad/glad.h"
#include <limits>
#include "Modules/Components/ActiveTag.h"
#include "Modules/EntityManagement/EntityManager.h"

#include "Modules/Render/Shaders/Shader.h"
#include "rei_behaviours/render/MeshRenderer.h"
#include "rei_behaviours/render/SpriteRenderer.h"
#include "rei_behaviours/transformation/Transform.h"

rei::render::DefaultRenderScenario::DefaultRenderScenario(
    GLFWwindow* target,
    const std::vector<std::unique_ptr<CustomRenderModule>>& customRenderModules)
    : BaseRenderScenario(target),
      _customRenderModules(customRenderModules),
      _cameraModule(std::make_shared<CameraModule>()),
      _gizmos(std::make_shared<Gizmos>(_cameraModule)),
      _bvh(std::make_shared<BVHRenderModule>(_gizmos)),
      _lighting(std::make_shared<LightingRenderModule>(_cameraModule)),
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
    if (!callback) return false;

    std::scoped_lock lock(_frameCaptureMutex);
    if (!_acceptFrameCapture || _frameCaptureCallback) return false;

    _frameCaptureCallback = callback;
    return true;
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
    glEnable(GL_MULTISAMPLE);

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

void rei::render::DefaultRenderScenario::ClearBuffer(const i32 clearMask, const i32 stencilMask) const
{
    glStencilMask(stencilMask);
    glClear(clearMask);
    glStencilMask(0x00);
}

void rei::render::DefaultRenderScenario::OnBeforeRender()
{
    _cameraModule->OnBeforeRender();
    _lighting->OnBeforeRender();
    _postProcessingModule->OnBeforeRender();
}

void rei::render::DefaultRenderScenario::Render()
{
    time::Stopwatch renderStopwatch;
    renderStopwatch.Start();
    {
        REI_PROFILE_SCOPE(profiling::markers::SCENE.Id);
        profiling::GpuTimer::Scope gpu(_gpuScene);
        const auto renderMode = _camera.Get().GetRenderMode();
        if (renderMode == WireframeLines || renderMode == WireframePoints)
        {
            RenderInWireframeMode();
        }
        else if (renderMode == SpotLightDepth || renderMode == RenderMode::SpotLightShadowMask)
        {
            RenderSpotLightPreview(renderMode);
        }
        else if (renderMode == Depth)
        {
            RenderInDepthMode();
        }
        else
        {
            RenderInNormalMode();
        }

    }
    renderStopwatch.Stop();
    GetDiagnostics().SetRenderCpuTime(renderStopwatch.ElapsedMs());

    // Dear ImGui's stock shader outputs display-encoded colors.
    glDisable(GL_FRAMEBUFFER_SRGB);
    _debugOverlayModule->Render();
    glEnable(GL_FRAMEBUFFER_SRGB);
    CaptureFrame(GL_BACK);

    time::Stopwatch presentStopwatch;
    presentStopwatch.Start();
    {
        REI_PROFILE_SCOPE(profiling::markers::SWAP.Id);
        glfwSwapBuffers(_target);
    }
    presentStopwatch.Stop();
    GetDiagnostics().SetPresentTime(presentStopwatch.ElapsedMs());
}

void rei::render::DefaultRenderScenario::RenderWithoutCamera()
{
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    Clear();
    CaptureFrame(GL_FRONT);
}

void rei::render::DefaultRenderScenario::RenderInWireframeMode() const
{
    auto renderMode = _camera.Get().GetRenderMode();
    if (renderMode == WireframeLines)
    {
        glPolygonMode(GL_FRONT_AND_BACK, GL_LINE);
    }
    else if (renderMode == WireframePoints)
    {
        glPolygonMode(GL_FRONT_AND_BACK, GL_POINT);
    }

    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    SetBackgroundColor(_camera.Get().GetBackgroundColor());
    ClearBuffer();

    RenderMeshRenderers((std::numeric_limits<i32>::lowest)(), SORTING_ORDER_POST_PROCESSING - 1);
    _uiRenderModule->Render();
    RenderMeshRenderers(SORTING_ORDER_POST_PROCESSING + 1, SORTING_ORDER_MAX_VALUE);
}

void rei::render::DefaultRenderScenario::RenderInNormalMode()
{
    glPolygonMode(GL_FRONT_AND_BACK, GL_FILL);

    _outline->RenderPass();
    const auto& directional = _lighting->GetDirectionalLight();
    if (directional.CastShadows && _directionalLightDepthMap.Render(directional.Direction, _cameraModule->GetViewMatrix(),
        _cameraModule->GetProjectionMatrix(), _lighting->GetDirectionalShadowCascades()))
        _lighting->BindDirectionalShadow(_directionalLightDepthMap);
    if (_lighting->HasSpotLights() && _spotLightDepthMap.Render(true)) _lighting->BindSpotShadows(_spotLightDepthMap);

    // main pass
    _mainFrameBuffer.EnableBuffer(_cameraModule->GetWidth(), _cameraModule->GetHeight());
    SetBackgroundColor(_cameraModule->GetBackgroundColor());
    ClearBuffer();

    if (GetEngine().IsEditor())
    {
        REI_PROFILE_SCOPE(profiling::markers::HELPERS.Id);
        _gridRenderModule->DrawGrids();
    }

    RenderMeshRenderers((std::numeric_limits<i32>::lowest)(), SORTING_ORDER_POST_PROCESSING - 1);

    const RenderContext context {
        _cameraModule->GetWidth(),
        _cameraModule->GetHeight()
    };

    {
        REI_PROFILE_SCOPE(profiling::markers::HELPERS.Id);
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
    // ------

    // post processing
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    ClearBuffer();
    _postProcessingModule->Render(_mainFrameBuffer);
    _outline->RenderOutlineFrame();
    // ------

    _uiRenderModule->Render();
    RenderMeshRenderers(SORTING_ORDER_POST_PROCESSING + 1, SORTING_ORDER_MAX_VALUE);
    _lighting->UnbindShadows();
}

void rei::render::DefaultRenderScenario::RenderInDepthMode() const
{
    glPolygonMode(GL_FRONT_AND_BACK, GL_FILL);

    _outline->RenderPass();

    // main pass
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    SetBackgroundColor(Color(0, 0, 0, 0));
    ClearBuffer();

    RenderMeshRenderersWithOverrideMaterial(_depthMaterial);
    _outline->RenderOutlineFrame();
    // ------
    _uiRenderModule->Render();
}

void rei::render::DefaultRenderScenario::RenderSpotLightPreview(const RenderMode mode)
{
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    constexpr f32 background[] = {0.025f, 0.025f, 0.025f, 1.0f};
    glClearBufferfv(GL_COLOR, 0, background);
    if (!_spotLightDepthMap.Render()) return;

    if (mode == SpotLightDepth) _spotLightDepthPreview.Render(_spotLightDepthMap);
    else _spotLightShadowMask.Render(_spotLightDepthMap, _cameraModule->GetProjectionMatrix() * _cameraModule->GetViewMatrix());
}

void rei::render::DefaultRenderScenario::Dispose()
{
    _spotLightShadowMask.Dispose();
    _spotLightDepthPreview.Dispose();
    _spotLightDepthMap.Dispose();
    _directionalLightDepthMap.Dispose();
    _gpuScene.Dispose();
    _gpuGeometry.Dispose();
    for (const auto& customRenderModule : std::views::reverse(_customRenderModules))
    {
        customRenderModule->Dispose();
    }

    FrameCaptureCallback callback;
    {
        std::scoped_lock lock(_frameCaptureMutex);
        _acceptFrameCapture = false;
        callback = std::move(_frameCaptureCallback);
    }

    if (callback) callback(nullptr, 0, 0);
    _debugOverlayModule->Dispose();
    Services::GetInstance()->ReleaseGizmos(_gizmos);
}

void rei::render::DefaultRenderScenario::CaptureFrame(const i32 readBuffer)
{
    FrameCaptureCallback callback;
    {
        std::scoped_lock lock(_frameCaptureMutex);
        callback = std::move(_frameCaptureCallback);
    }

    if (!callback) return;
    REI_PROFILE_SCOPE(profiling::markers::CAPTURE.Id);
    i32 width = 0;
    i32 height = 0;
    glfwGetFramebufferSize(_target, &width, &height);
    if (width <= 0 || height <= 0)
    {
        callback(nullptr, 0, 0);
        return;
    }

    const auto rowSize = static_cast<size_t>(width) * 4;
    std::vector<u8> pixels(rowSize * static_cast<size_t>(height));
    glReadBuffer(readBuffer);
    glReadPixels(0, 0, width, height, GL_RGBA, GL_UNSIGNED_BYTE, pixels.data());

    for (i32 y = 0; y < height / 2; y++)
    {
        auto top = pixels.begin() + static_cast<ptrdiff_t>(static_cast<size_t>(y) * rowSize);
        auto bottom = pixels.begin() + static_cast<ptrdiff_t>(static_cast<size_t>(height - y - 1) * rowSize);
        std::swap_ranges(top, top + static_cast<ptrdiff_t>(rowSize), bottom);
    }

    callback(pixels.data(), width, height);
}

void rei::render::DefaultRenderScenario::SetBackgroundColor(const Color& color) const
{
    const auto linear = color.ToLinear();
    glClearColor(linear.r, linear.g, linear.b, linear.a);
}

void rei::render::DefaultRenderScenario::RenderMeshRenderers(const i32 minSortingOrder, const i32 maxSortingOrder) const
{
    REI_PROFILE_SCOPE(profiling::markers::GEOMETRY.Id);
    profiling::GpuTimer::Scope gpu(_gpuGeometry);
    ECS_WORLD(rei::GetInternalWorld());
    const auto meshRenderers = FILTER(MeshRenderer, ActiveTag);

    FOR(e, meshRenderers)
    {
        auto& meshRenderer = GET(e, rei::render::MeshRenderer);
        if (!meshRenderer.IsEnabled()) continue;

        auto& material = meshRenderer.GetRenderMaterial();
        const auto sortingOrder = material.GetSortingOrder();

        if (sortingOrder < minSortingOrder || sortingOrder > maxSortingOrder) continue;

        const Shader& shader = material.GetShader();
        const auto modelMatrix = GetRenderModelMatrix(meshRenderer.GetTransform());
        const auto& model = meshRenderer.GetModel();
        _lighting->SetLightValues(shader, model.IsLoaded() ? model->GetBounds() : math::Bounds{}, modelMatrix, e);
        {
            REI_PROFILE_SCOPE(profiling::markers::OBJECT_DATA.Id);
            shader.SetViewMatrices(_cameraModule->GetProjectionMatrix(), _cameraModule->GetViewMatrix(), modelMatrix);
        }
        meshRenderer.Render();
    }

    RenderSpriteRenderers(minSortingOrder, maxSortingOrder);
}

void rei::render::DefaultRenderScenario::RenderMeshRenderersWithOverrideMaterial(const assets::AssetRef<Material>& material) const
{
    REI_PROFILE_SCOPE(profiling::markers::GEOMETRY.Id);
    profiling::GpuTimer::Scope gpu(_gpuGeometry);
    ECS_WORLD(rei::GetInternalWorld());
    const auto meshRenderers = FILTER(MeshRenderer, ActiveTag);

    FOR(e, meshRenderers)
    {
        auto& meshRenderer = GET(e, rei::render::MeshRenderer);
        if (!meshRenderer.IsEnabled()) continue;

        const auto originalMaterial = meshRenderer.GetMaterial();
        meshRenderer.SetMaterial(material);

        const Shader& shader = meshRenderer.GetRenderMaterial().GetShader();
        const auto modelMatrix = GetRenderModelMatrix(meshRenderer.GetTransform());
        const auto& model = meshRenderer.GetModel();
        _lighting->SetLightValues(shader, model.IsLoaded() ? model->GetBounds() : math::Bounds{}, modelMatrix, e);
        {
            REI_PROFILE_SCOPE(profiling::markers::OBJECT_DATA.Id);
            shader.SetViewMatrices(_cameraModule->GetProjectionMatrix(), _cameraModule->GetViewMatrix(), modelMatrix);
        }
        meshRenderer.Render();

        meshRenderer.SetMaterial(originalMaterial);
    }
    
    RenderSpriteRenderersWithOverrideMaterial(material);
}

void rei::render::DefaultRenderScenario::RenderSpriteRenderers(const i32 minSortingOrder, const i32 maxSortingOrder) const
{
    ECS_WORLD(rei::GetInternalWorld());
    const auto spriteRenderers = FILTER(SpriteRenderer, ActiveTag);

    FOR(e, spriteRenderers)
    {
        auto& spriteRenderer = GET(e, rei::render::SpriteRenderer);
        if (!spriteRenderer.IsEnabled()) continue;

        auto& material = spriteRenderer.GetRenderMaterial();
        const auto sortingOrder = material.GetSortingOrder();

        if (sortingOrder < minSortingOrder || sortingOrder > maxSortingOrder) continue;

        const Shader& shader = material.GetShader();
        const auto modelMatrix = GetRenderModelMatrix(spriteRenderer.GetTransform());
        const auto& model = spriteRenderer.GetModel();
        _lighting->SetLightValues(shader, model.IsLoaded() ? model->GetBounds() : math::Bounds{}, modelMatrix, e);
        {
            REI_PROFILE_SCOPE(profiling::markers::OBJECT_DATA.Id);
            shader.SetViewMatrices(_cameraModule->GetProjectionMatrix(), _cameraModule->GetViewMatrix(), modelMatrix);
        }
        spriteRenderer.Render();
    }
}

void rei::render::DefaultRenderScenario::RenderSpriteRenderersWithOverrideMaterial(const assets::AssetRef<Material>& material) const
{
    ECS_WORLD(rei::GetInternalWorld());
    const auto spriteRenderers = FILTER(SpriteRenderer, ActiveTag);

    FOR(e, spriteRenderers)
    {
        auto& spriteRenderer = GET(e, rei::render::SpriteRenderer);
        if (!spriteRenderer.IsEnabled()) continue;
        if (!spriteRenderer.GetModel().IsLoaded()) continue;

        const Shader& shader = material->GetShader();
        const auto modelMatrix = GetRenderModelMatrix(spriteRenderer.GetTransform());
        const auto& model = spriteRenderer.GetModel();
        _lighting->SetLightValues(shader, model.IsLoaded() ? model->GetBounds() : math::Bounds{}, modelMatrix, e);
        {
            REI_PROFILE_SCOPE(profiling::markers::OBJECT_DATA.Id);
            shader.SetViewMatrices(_cameraModule->GetProjectionMatrix(), _cameraModule->GetViewMatrix(), modelMatrix);
        }
        material->Use();

        for (const auto& mesh : spriteRenderer.GetModel()->GetMeshes())
        {
            mesh.Render();
        }
    }
}
