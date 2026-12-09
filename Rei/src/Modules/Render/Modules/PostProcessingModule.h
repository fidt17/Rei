#pragma once
#include <optional>
#include "Common/Profiling/GpuTimer.h"
#include "Modules/Render/Material/Material.h"
#include "Modules/Render/Mesh/VertexObjects/QuadVertexData.h"
#include "Modules/Render/Modules/CameraModule.h"
#include "Modules/Render/RenderScenario/FrameBuffer.h"
#include "rei_data_assets/render/RendererSettings.h"

namespace rei::render
{
    class PostProcessingModule
    {
    public:
        explicit PostProcessingModule(const std::shared_ptr<CameraModule>& cameraModule);

        void Setup();
        void OnBeforeRender(const RendererSettings& settings = RendererSettings::Fallback());
        void Render(const FrameBuffer& frameBuffer);
        void OnAfterRender();

    private:
        struct UniformState
        {
            u64 ProgramRevision = 0;
            f32 ExposureEV = 0;
            ToneMappingMode ToneMapping = Off;
        };

        struct OutputState
        {
            assets::AssetRef<Material> Material;
            UniformState Uniforms;
        };

        OutputState& GetOutput(RenderMode renderMode);
        static void UpdateUniforms(const Shader& shader, const RendererSettings& settings, UniformState& state);
        void DrawTexture(const Shader& shader, u32 texture) const;
        void RenderFxaa(const Shader& outputShader, const FrameBuffer& frameBuffer, i32 width, i32 height);

        OutputState _overlayOutput;
        OutputState _grayscaleOutput;
        OutputState _inversionOutput;
        const Shader* _activeShader = nullptr;
        std::shared_ptr<CameraModule> _cameraModule;
        assets::AssetRef<Shader> _fxaaShader;
        std::optional<FrameBuffer> _fxaaInput;
        profiling::GpuTimer _gpuFxaa{profiling::markers::GPU_FXAA_NS.Id, profiling::markers::GPU_FXAA_SAMPLES.Id};
        bool _fxaaEnabled = false;

        QuadVertexData _quadVertexData;
    };
}
