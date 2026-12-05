#pragma once
#include <memory>
#include <mutex>
#include <vector>

#include "Common/Profiling/GpuTimer.h"
#include "BaseRenderScenario.h"
#include "FrameBuffer.h"
#include "Modules/Render/CustomRenderModule.h"
#include "Modules/Render/Material/Material.h"
#include "Modules/Render/Modules/BVHRenderModule.h"
#include "Modules/Render/Modules/CameraModule.h"
#include "Modules/Render/Modules/Gizmos.h"
#include "Modules/Render/Modules/GridRenderModule.h"
#include "Modules/Render/Modules/LightingRenderModule.h"
#include "Modules/Render/Modules/DebugOverlayModule.h"
#include "Modules/Render/Modules/OutlineRenderModule.h"
#include "Modules/Render/Modules/PostProcessingModule.h"
#include "Modules/Render/Modules/UIRenderModule.h"
#include "Modules/Render/Lighting/Shadows/SpotLightDepthMap.h"
#include "Modules/Render/Lighting/Shadows/DirectionalLightDepthMap.h"
#include "Modules/Render/Lighting/Shadows/SpotLightDepthPreview.h"
#include "Modules/Render/Lighting/Shadows/SpotLightShadowMask.h"

namespace rei::render
{
    class Shader;
    class PointLight;
    class AmbientLight;

    class DefaultRenderScenario : public BaseRenderScenario
    {
    public:
        explicit DefaultRenderScenario(
            GLFWwindow* target,
            const std::vector<std::unique_ptr<CustomRenderModule>>& customRenderModules);

        void Setup() override;
        void OnBeforeRender() override;
        void Render() override;
        void OnAfterRender() override;
        void RenderWithoutCamera() override;
        bool RequestFrameCapture(const FrameCaptureCallback& callback) override;
        void Dispose() override;

    private:
        void RenderScene(RenderMode mode);
        void RenderDebugOverlay();
        void RenderInWireframeMode(RenderMode mode) const;
        void RenderInNormalMode();
        void RenderInDepthMode() const;
        void RenderSpotLightPreview(RenderMode mode);
        void CaptureFrame(i32 readBuffer);
        
        void SetBackgroundColor(const Color& color) const;
        void ClearBuffer(i32 clearMask = GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT | GL_STENCIL_BUFFER_BIT, i32 stencilMask = 0xFF) const;

        void RenderMeshRenderers(i32 minSortingOrder, i32 maxSortingOrder) const;
        void RenderMeshRenderersWithOverrideMaterial(const assets::AssetRef<Material>& material) const;
        void RenderSpriteRenderers(i32 minSortingOrder, i32 maxSortingOrder) const;
        void RenderSpriteRenderersWithOverrideMaterial(const assets::AssetRef<Material>& material) const;

    public:
        void SetCamera(const ecs::ComponentRef<Camera>& camera) override
        {
            BaseRenderScenario::SetCamera(camera);
            _cameraModule->SetCamera(camera);
        }

    private:
        const std::vector<std::unique_ptr<CustomRenderModule>>& _customRenderModules;
        std::shared_ptr<CameraModule> _cameraModule;
        std::shared_ptr<Gizmos> _gizmos;
        std::shared_ptr<BVHRenderModule> _bvh;
        std::shared_ptr<LightingRenderModule> _lighting;
        std::shared_ptr<OutlineRenderModule> _outline;
        std::shared_ptr<PostProcessingModule> _postProcessingModule;
        std::shared_ptr<GridRenderModule> _gridRenderModule;
        std::shared_ptr<DebugOverlayModule> _debugOverlayModule;
        std::shared_ptr<UIRenderModule> _uiRenderModule;

        mutable profiling::GpuTimer _gpuScene{profiling::markers::GPU_SCENE_NS.Id, profiling::markers::GPU_SCENE_SAMPLES.Id};
        mutable profiling::GpuTimer _gpuGeometry{profiling::markers::GPU_GEOMETRY_NS.Id, profiling::markers::GPU_GEOMETRY_SAMPLES.Id};
        SpotLightDepthMap _spotLightDepthMap;
        DirectionalLightDepthMap _directionalLightDepthMap;
        SpotLightDepthPreview _spotLightDepthPreview;
        SpotLightShadowMask _spotLightShadowMask;
        FrameBuffer _mainFrameBuffer{0, 0, FrameBufferFormat::LinearHdr};
        std::mutex _frameCaptureMutex;
        FrameCaptureCallback _frameCaptureCallback;
        bool _acceptFrameCapture = true;

        assets::AssetRef<Material> _depthMaterial{};
    };
}
