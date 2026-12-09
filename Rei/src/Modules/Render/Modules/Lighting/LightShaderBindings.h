#pragma once
#include <array>
#include <functional>
#include <optional>
#include <span>
#include <unordered_map>

#include "Frame/LightSnapshot.h"
#include "Shadows/ShadowMaps.h"

namespace rei::render
{
    class CameraModule;
    class Shader;

    class LightShaderBindings
    {
        static constexpr u32 POINT_COUNT_SLOT = 2 + REI_MAX_POINT_LIGHTS_COUNT * 4;
        static constexpr u32 SPOT_START_SLOT = POINT_COUNT_SLOT + 1;
        static constexpr u32 SPOT_FIELDS_PER_LIGHT = 8;
        static constexpr u32 SPOT_COUNT_SLOT = SPOT_START_SLOT + REI_MAX_SPOT_LIGHTS_COUNT * SPOT_FIELDS_PER_LIGHT;
        static constexpr u32 SHADOW_COUNT_SLOT = SPOT_COUNT_SLOT + 1;
        static constexpr u32 SHADOW_PROJECTION_START_SLOT = SHADOW_COUNT_SLOT + 1;
        static constexpr u32 DIRECTIONAL_STRENGTH_SLOT = SHADOW_PROJECTION_START_SLOT + RendererSettings::MAX_SPOT_SHADOW_CASTERS;
        static constexpr u32 DIRECTIONAL_COLOR_SLOT = DIRECTIONAL_STRENGTH_SLOT + 1;
        static constexpr u32 DIRECTIONAL_DIRECTION_SLOT = DIRECTIONAL_COLOR_SLOT + 1;
        static constexpr u32 DIRECTIONAL_CASCADE_COUNT_SLOT = DIRECTIONAL_DIRECTION_SLOT + 1;
        static constexpr u32 DIRECTIONAL_CASCADE_START_SLOT = DIRECTIONAL_CASCADE_COUNT_SLOT + 1;
        static constexpr u32 FIELDS_PER_DIRECTIONAL_CASCADE = 3;
        static constexpr u32 LIGHT_UNIFORM_COUNT = DIRECTIONAL_CASCADE_START_SLOT + FIELDS_PER_DIRECTIONAL_CASCADE * RendererSettings::MAX_DIRECTIONAL_SHADOW_CASCADES;
        using LightLocations = std::array<i32, LIGHT_UNIFORM_COUNT>;

    public:
        class Program
        {
        public:
            bool UsesLocalLights() const { return _usesLocalLights; }
            bool UsesSpotLights() const { return _usesSpotLights; }

        private:
            friend class LightShaderBindings;
            LightLocations _locations;
            bool _usesLocalLights = false;
            bool _usesSpotLights = false;
            bool _hasSpotShadowSampler = false;
            i32 _ambientOcclusionEnabled = -1;
            mutable std::optional<std::reference_wrapper<const Shader>> _ambientOcclusionShader;
            mutable u64 _pointUniformRevision = 0;
            mutable i32 _previousPointCount = REI_MAX_POINT_LIGHTS_COUNT;
            mutable bool _directionalProjectionsSet = false;
            mutable bool _spotProjectionsSet = false;
        };

        struct FrameLights
        {
            const LightSnapshot& Snapshot;
            const ShadowMaps& Shadows;
            CameraModule& Camera;
            bool AmbientOcclusionEnabled = false;
        };

        struct ObjectLights
        {
            std::span<const u64> Point;
            std::span<const u64> Spot;
        };

        static void BindShadowMaps(const ShadowMaps& maps);
        static void UnbindShadowMaps(const ShadowMaps& maps);
        static void BindAmbientOcclusion(u32 texture);

        const Program& GetProgram(const Shader& shader) const;
        void Apply(const Shader& shader, const Program& program, const FrameLights& frame, const ObjectLights& object) const;
        void EndAmbientOcclusion();
        void EndFrame();

    private:
        static void SetDirectionalValues(const Shader& shader, const Program& program, const FrameLights& frame);
        static void SetPointValues(const Shader& shader, const Program& program, const LightSnapshot& snapshot, std::span<const u64> lights);
        static void SetSpotValues(const Shader& shader, const Program& program, const FrameLights& frame, std::span<const u64> lights);

        mutable std::unordered_map<u64, Program> _programs;
    };
}
