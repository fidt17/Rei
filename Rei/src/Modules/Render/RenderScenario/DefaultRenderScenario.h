#pragma once
#include <memory>
#include <vector>

#include "Common/Profiling/GpuTimer.h"
#include "BaseRenderScenario.h"
#include "FrameBuffer.h"
#include "Modules/Render/CustomRenderModule.h"
#include "Modules/Render/FrameModelMatrices.h"
#include "Modules/Render/FrameMeshCollector.h"
#include "Modules/Render/Material/Material.h"
#include "Modules/Render/Modules/AmbientOcclusion/SsaoBlurPass.h"
#include "Modules/Render/Modules/AmbientOcclusion/SsaoPass.h"
#include "Modules/Render/Modules/CameraModule.h"
#include "Modules/Render/Modules/Geometry/DepthNormalsPass.h"
#include "Modules/Render/Modules/Geometry/GeometryRenderModule.h"
#include "Modules/Render/Modules/Overlay/Gizmos.h"
#include "Modules/Render/Modules/Overlay/GridRenderModule.h"
#include "Modules/Render/Modules/Lighting/LightingRenderModule.h"
#include "Modules/Render/Modules/Overlay/DebugOverlayModule.h"
#include "Modules/Render/Modules/Overlay/CameraBufferPreview.h"
#include "Modules/Render/Modules/Overlay/OutlineRenderModule.h"
#include "Modules/Render/Modules/PostProcessingModule.h"
#include "Modules/Render/Modules/UIRenderModule.h"

namespace rei::render
{
    class DefaultRenderScenario : public BaseRenderScenario
    {
    public:
        explicit DefaultRenderScenario(
            GLFWwindow* target,
            const std::vector<std::unique_ptr<CustomRenderModule>>& customRenderModules);

        void Setup() override;
        void OnBeforeRender(const RendererSettings& settings) override;
        void Render() override;
        void OnAfterRender() override;
        void RenderWithoutCamera() override;
        bool RequestFrameCapture(const FrameCaptureCallback& callback) override;
        void Dispose() override;

    private:
        void RenderScene(RenderMode mode);
        void RenderShadowedScene(RenderMode mode);
        void RenderHdrScene(std::span<const FrameMesh> meshes, RenderMode mode);
        void RenderDirectionalCascadePreview(std::span<const FrameMesh> meshes);
        void RenderSceneHelpers();
        void RenderToScreen(RenderMode mode) const;
        void RenderSceneGeometry() const;
        void RenderUiAndOverlayGeometry() const;

        void RenderInWireframeMode() const;
        void RenderCameraBuffers(RenderMode mode);
        u32 RenderAmbientOcclusion(std::span<const FrameMesh> meshes);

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
        FrameModelMatrices _modelMatrices;
        FrameMeshCollector _frameMeshes;
        std::shared_ptr<LightingRenderModule> _lighting;
        GeometryRenderModule _geometry;
        DepthNormalsPass _depthNormals;
        SsaoPass _ssao;
        SsaoBlurPass _ssaoBlur;
        CameraBufferPreview _cameraBufferPreview;
        std::shared_ptr<OutlineRenderModule> _outline;
        std::shared_ptr<PostProcessingModule> _postProcessingModule;
        std::shared_ptr<GridRenderModule> _gridRenderModule;
        std::shared_ptr<DebugOverlayModule> _debugOverlayModule;
        std::shared_ptr<UIRenderModule> _uiRenderModule;

        mutable profiling::GpuTimer _gpuScene{profiling::markers::GPU_SCENE_NS.Id, profiling::markers::GPU_SCENE_SAMPLES.Id};
        mutable profiling::GpuTimer _gpuGeometry{profiling::markers::GPU_GEOMETRY_NS.Id, profiling::markers::GPU_GEOMETRY_SAMPLES.Id};
        mutable profiling::GpuTimer _gpuOverlayGeometry{profiling::markers::GPU_OVERLAY_GEOMETRY_NS.Id, profiling::markers::GPU_OVERLAY_GEOMETRY_SAMPLES.Id};
        mutable profiling::GpuTimer _gpuOutput{profiling::markers::GPU_OUTPUT_NS.Id, profiling::markers::GPU_OUTPUT_SAMPLES.Id};
        profiling::GpuTimer _gpuMsaaResolve{profiling::markers::GPU_MSAA_RESOLVE_NS.Id, profiling::markers::GPU_MSAA_RESOLVE_SAMPLES.Id};
        i32 _msaaSamples = 0;
        bool _ambientOcclusionEnabled = false;
        FrameBuffer _mainFrameBuffer{0, 0, FrameBufferFormat::LinearHdr};
        FrameCapture _frameCapture;

        assets::AssetRef<Material> _directionalCascadeMaterial;
    };
}
