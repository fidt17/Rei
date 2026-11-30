#pragma once
#include "Common/Math/Bounds.h"
#include "Modules/Render/RenderScenario/CameraModule.h"
#include "Modules/Render/Shaders/Shader.h"
#include "Modules/Render/Lighting/LightSnapshot.h"
#include "Modules/Render/Lighting/LightSelector.h"
#include "SpotLightDepthMap.h"
#include <unordered_set>

namespace rei::render
{
    class LightingRenderModule
    {
    private:
        static constexpr u32 POINT_COUNT_SLOT = 2 + REI_MAX_POINT_LIGHTS_COUNT * 4;
        static constexpr u32 SPOT_START_SLOT = POINT_COUNT_SLOT + 1;
        static constexpr u32 SPOT_FIELDS_PER_LIGHT = 8;
        static constexpr u32 SPOT_COUNT_SLOT = SPOT_START_SLOT + REI_MAX_SPOT_LIGHTS_COUNT * SPOT_FIELDS_PER_LIGHT;
        static constexpr u32 SHADOW_COUNT_SLOT = SPOT_COUNT_SLOT + 1;
        static constexpr u32 SHADOW_PROJECTION_START_SLOT = SHADOW_COUNT_SLOT + 1;
        static constexpr u32 LIGHT_UNIFORM_COUNT = SHADOW_PROJECTION_START_SLOT + SpotLightDepthMap::MAX_LIGHTS;
        using LightLocations = std::array<i32, LIGHT_UNIFORM_COUNT>;

    public:
        explicit LightingRenderModule(const std::shared_ptr<CameraModule>& cameraModule);

        void OnBeforeRender();
        bool HasSpotLights() const { return _snapshot.GetSpotLightLimit() > 0 && !_snapshot.GetSpotLights().empty(); }
        void BindSpotShadows(const SpotLightDepthMap& map);
        void UnbindSpotShadows();

        void SetLightValues(const Shader& shader, const math::Bounds& localBounds = {}, const glm::mat4& modelMatrix = glm::mat4(1), ecs::Entity object = ecs::NULL_ENTITY) const;

    private:
        const LightLocations& GetLightLocations(const Shader& shader) const;

    private:
        std::shared_ptr<CameraModule> _cameraModule;
        
        LightSnapshot _snapshot;
        LightSelector _selector;
        const SpotLightDepthMap* _spotShadowMap = nullptr;
        i32 _spotShadowUnit = 0;
        i32 _previousSpotShadowTexture = 0;
        i32 _previousSpotShadowSampler = 0;
        mutable std::unordered_set<u64> _shadowProjectionPrograms;
        // Bounded to programs used this frame; locations themselves are cached by Shader.
        mutable std::unordered_map<u64, LightLocations> _lightLocations;

    };
}
