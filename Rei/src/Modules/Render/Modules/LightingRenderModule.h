#pragma once
#include "Common/Math/Bounds.h"
#include "Modules/Render/Modules/CameraModule.h"
#include "Modules/Render/Shaders/Shader.h"
#include "Modules/Render/Lighting/Frame/LightSnapshot.h"
#include "Modules/Render/Lighting/Frame/LightSelector.h"
#include <unordered_set>

namespace rei::render
{
    class DirectionalLightDepthMap;
    class SpotLightDepthMap;

    class LightingRenderModule
    {
    private:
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
        static constexpr u32 DIRECTIONAL_CASCADE_DEBUG_SLOT = DIRECTIONAL_CASCADE_COUNT_SLOT + 1;
        static constexpr u32 DIRECTIONAL_CASCADE_START_SLOT = DIRECTIONAL_CASCADE_DEBUG_SLOT + 1;
        static constexpr u32 FIELDS_PER_DIRECTIONAL_CASCADE = 3;
        static constexpr u32 LIGHT_UNIFORM_COUNT = DIRECTIONAL_CASCADE_START_SLOT + FIELDS_PER_DIRECTIONAL_CASCADE * RendererSettings::MAX_DIRECTIONAL_SHADOW_CASCADES;
        using LightLocations = std::array<i32, LIGHT_UNIFORM_COUNT>;

    public:
        explicit LightingRenderModule(const std::shared_ptr<CameraModule>& cameraModule);

        void OnBeforeRender();
        void RenderShadows(DirectionalLightDepthMap& directionalMap, SpotLightDepthMap& spotMap);
        const RendererSettings::SpotShadows& GetSpotShadows() const { return _snapshot.Settings.SpotShadows; }
        void OnAfterRender();

        void SetLightValues(const Shader& shader, const math::Bounds& localBounds = {}, const glm::mat4& modelMatrix = glm::mat4(1), ecs::Entity object = ecs::NULL_ENTITY) const;

    private:
        void SetDirectionalValues(const Shader& shader, const LightLocations& locations) const;
        void SetPointValues(const Shader& shader, const LightLocations& locations, const LightSelector::Selection& selected) const;
        void SetSpotValues(const Shader& shader, const LightLocations& locations, const LightSelector::Selection& spots) const;
        const LightLocations& GetLightLocations(const Shader& shader) const;

    private:
        std::shared_ptr<CameraModule> _cameraModule;
        
        LightSnapshot _snapshot;
        LightSelector _selector;
        SpotLightDepthMap* _spotShadowMap = nullptr;
        DirectionalLightDepthMap* _directionalShadowMap = nullptr;
        mutable std::unordered_set<u64> _shadowProjectionPrograms;
        mutable std::unordered_set<u64> _directionalProjectionPrograms;
        // Bounded to programs used this frame; locations themselves are cached by Shader.
        mutable std::unordered_map<u64, LightLocations> _lightLocations;

    };
}
