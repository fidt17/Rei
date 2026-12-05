#pragma once
#include <memory>
#include <vector>

#include "Common/Profiling/GpuTimer.h"
#include "BaseRenderScenario.h"
#include "FrameBuffer.h"
#include "Modules/Render/CustomRenderModule.h"
#include "Modules/Render/Material/Material.h"
#include "Modules/Render/Modules/BVHRenderModule.h"
#include "Modules/Render/Modules/CameraModule.h"
#include "Modules/Render/Modules/GeometryRenderModule.h"
#include "Modules/Render/Modules/Gizmos.h"
#include "Modules/Render/Modules/GridRenderModule.h"
#include "Modules/Render/Modules/Lighting/LightingRenderModule.h"
#include "Modules/Render/Modules/DebugOverlayModule.h"
#include "Modules/Render/Modules/OutlineRenderModule.h"
#include "Modules/Render/Modules/PostProcessingModule.h"
#include "Modules/Render/Modules/UIRenderModule.h"
#include "Modules/Render/Modules/Lighting/Shadows/SpotLightDepthMap.h"
#include "Modules/Render/Modules/Lighting/Shadows/DirectionalLightDepthMap.h"
#include "Modules/Render/Modules/Lighting/Shadows/SpotLightDepthPreview.h"
#include "Modules/Render/Modules/Lighting/Shadows/SpotLightShadowMask.h"

namespace rei::render
{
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
        void RenderInNormalMode();
        void PrepareOutlineAndShadows();
        void RenderHdrScene();
        void RenderSceneHelpers();
        void RenderToScreen() const;
        void RenderSceneGeometry() const;
        void RenderUiAndOverlayGeometry() const;

        void RenderInWireframeMode(RenderMode mode) const;
        void RenderInDepthMode() const;
        void RenderSpotLightPreview(RenderMode mode);
        void RenderDebugOverlay();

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
        GeometryRenderModule _geometry;
        std::shared_ptr<OutlineRenderModule> _outline;
        std::shared_ptr<PostProcessingModule> _postProcessingModule;
        std::shared_ptr<GridRenderModule> _gridRenderModule;
        std::shared_ptr<DebugOverlayModule> _debugOverlayModule;
        std::shared_ptr<UIRenderModule> _uiRenderModule;

        mutable profiling::GpuTimer _gpuScene{profiling::markers::GPU_SCENE_NS.Id, profiling::markers::GPU_SCENE_SAMPLES.Id};
        SpotLightDepthMap _spotLightDepthMap;
        DirectionalLightDepthMap _directionalLightDepthMap;
        SpotLightDepthPreview _spotLightDepthPreview;
        SpotLightShadowMask _spotLightShadowMask;
        FrameBuffer _mainFrameBuffer{0, 0, FrameBufferFormat::LinearHdr};
        FrameCapture _frameCapture;

        assets::AssetRef<Material> _depthMaterial{};
    };
}
