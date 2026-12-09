#pragma once
#include "Modules/Render/ToneMappingMode.h"
#include <algorithm>
#include <array>
#include <vector>
#include <cmath>

namespace rei::render
{
    // Project rendering settings. Serialization and dependency loading use the project registry.
    class RendererSettings
    {
        DATA_ASSET_BODY(RendererSettings)

        REI_RANGE(-16.0f, 16.0f)
        SERIALIZE f32 _exposure = 0;
        SERIALIZE ToneMappingMode _toneMapping = Reinhard;
        SERIALIZE bool _fxaa = true;
        SERIALIZE bool _ambientOcclusion = false;
        SERIALIZE i32 _msaaSamples = 4;
        SERIALIZE i32 _frameRateLimit = 60;
        REI_RANGE(0, 8)
        SERIALIZE i32 _maxPointLights = 4;
        REI_RANGE(0, 8)
        SERIALIZE i32 _maxSpotLights = 4;
        REI_RANGE(1, 4)
        SERIALIZE i32 _directionalShadowCascades = 2;
        REI_RANGE(0.0f, 1000.0f)
        SERIALIZE f32 _directionalShadowDistance = 100.0f;
        SERIALIZE i32 _directionalShadowResolution = 1024;
        REI_RANGE(0.0f, 50.0f)
        SERIALIZE f32 _cascadeBlendPercent = 10.0f;
        REI_RANGE(0.0f, 100.0f)
        SERIALIZE f32 _shadowDistanceFadePercent = 10.0f;
        SERIALIZE std::vector<f32> _cascadeSplits2 = {25.0f};
        SERIALIZE std::vector<f32> _cascadeSplits3 = {11.111111f, 44.444444f};
        SERIALIZE std::vector<f32> _cascadeSplits4 = {6.25f, 25.0f, 56.25f};
        REI_RANGE(0, 2)
        SERIALIZE i32 _maxSpotShadowCasters = 2;
        SERIALIZE i32 _spotShadowResolution = 1024;

    public:
        static constexpr i32 MAX_DIRECTIONAL_SHADOW_CASCADES = 4;
        static constexpr i32 MAX_SPOT_SHADOW_CASTERS = 2;

        struct DirectionalShadows
        {
            i32 Count = 2;
            i32 Resolution = 1024;
            f32 Distance = 100;
            f32 BlendFraction = 0.1f;
            f32 FadeFraction = 0.1f;
            std::array<f32, MAX_DIRECTIONAL_SHADOW_CASCADES> Splits{0.25f, 1.0f};
        };

        struct SpotShadows
        {
            i32 MaxCasters = MAX_SPOT_SHADOW_CASTERS;
            i32 Resolution = 1024;
        };

        static const RendererSettings& Fallback()
        {
            static const RendererSettings settings = []
            {
                RendererSettings fallback;
                fallback.SetToneMapping(Off);
                return fallback;
            }();
            return settings;
        }

        f32 GetExposure() const { return std::isfinite(_exposure) ? std::clamp(_exposure, -16.0f, 16.0f) : 0.0f; }
        f32 GetExposureEV() const { return GetExposure(); }
        ToneMappingMode GetToneMapping() const { return _toneMapping == Reinhard ? Reinhard : Off; }
        bool IsFxaaEnabled() const { return _fxaa; }
        bool IsAmbientOcclusionEnabled() const { return _ambientOcclusion; }
        i32 GetMsaaSamples() const { return _msaaSamples == 2 || _msaaSamples == 4 || _msaaSamples == 8 ? _msaaSamples : 0; }
        i32 GetFrameRateLimit() const
        {
            return _frameRateLimit == 0 || _frameRateLimit == 30 || _frameRateLimit == 60 || _frameRateLimit == 120 ? _frameRateLimit : 60;
        }
        i32 GetMaxPointLights() const { return std::clamp(_maxPointLights, 0, REI_MAX_POINT_LIGHTS_COUNT); }
        i32 GetMaxSpotLights() const { return std::clamp(_maxSpotLights, 0, REI_MAX_SPOT_LIGHTS_COUNT); }

        i32 GetDirectionalShadowCascades() const { return std::clamp(_directionalShadowCascades, 1, MAX_DIRECTIONAL_SHADOW_CASCADES); }

        DirectionalShadows GetDirectionalShadows() const
        {
            DirectionalShadows settings;
            settings.Count = GetDirectionalShadowCascades();
            settings.Resolution = ValidateResolution(_directionalShadowResolution);
            settings.Distance = ClampFinite(_directionalShadowDistance, 100, 1000);
            settings.BlendFraction = ClampFinite(_cascadeBlendPercent, 10, 50) / 100;
            settings.FadeFraction = ClampFinite(_shadowDistanceFadePercent, 10, 100) / 100;

            const auto& splits = settings.Count == 2 ? _cascadeSplits2 : settings.Count == 3 ? _cascadeSplits3 : _cascadeSplits4;
            bool valid = splits.size() == static_cast<size_t>(settings.Count - 1);
            f32 previous = 0;
            for (const auto split : splits)
            {
                if (!valid || !std::isfinite(split) || split - previous < 0.999f || split > 99)
                {
                    valid = false;
                    break;
                }
                previous = split;
            }
            for (i32 i = 0; i < settings.Count - 1; ++i)
            {
                const auto step = static_cast<f32>(i + 1) / settings.Count;
                settings.Splits[i] = valid ? splits[i] / 100 : step * step;
            }
            settings.Splits[settings.Count - 1] = 1;
            return settings;
        }

        SpotShadows GetSpotShadows() const
        {
            return {std::clamp(_maxSpotShadowCasters, 0, MAX_SPOT_SHADOW_CASTERS), ValidateResolution(_spotShadowResolution)};
        }

        void SetDirectionalShadowCascades(i32 count) { _directionalShadowCascades = count; }
        void SetExposure(f32 exposure) { _exposure = exposure; }
        void SetExposureEV(f32 exposureEV) { SetExposure(exposureEV); }
        void SetToneMapping(ToneMappingMode toneMapping) { _toneMapping = toneMapping; }
        void SetFxaaEnabled(bool enabled) { _fxaa = enabled; }
        void SetAmbientOcclusionEnabled(bool enabled) { _ambientOcclusion = enabled; }
        void SetMaxPointLights(i32 maxPointLights) { _maxPointLights = maxPointLights; }
        void SetMaxSpotLights(i32 maxSpotLights) { _maxSpotLights = maxSpotLights; }

    private:
        static f32 ClampFinite(f32 value, f32 fallback, f32 maximum)
        {
            return std::isfinite(value) ? std::clamp(value, 0.0f, maximum) : fallback;
        }

        static i32 ValidateResolution(i32 resolution)
        {
            return resolution == 512 || resolution == 2048 ? resolution : 1024;
        }
    };
}
