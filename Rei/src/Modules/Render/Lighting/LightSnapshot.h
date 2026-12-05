#pragma once
#include "rei_behaviours/render/camera/Camera.h"
#include "rei_behaviours/render/light/AmbientLight.h"
#include "rei_behaviours/render/light/DirectionalLight.h"
#include "rei_behaviours/render/light/PointLight.h"
#include "rei_behaviours/render/light/SpotLight.h"

namespace rei::render
{
    class LightSnapshot
    {
    public:
        struct DirectionalLightData
        {
            math::Vector3 Direction{0, 0, 1};
            Color LinearColor{0, 0, 0, 1};
            f32 Strength = 0;
            bool CastShadows = false;
        };

        struct PointLightData
        {
            ecs::Entity Entity = ecs::NULL_ENTITY;
            math::Vector3 Position{};
            f32 Strength = 0;
            f32 Range = 0;
            Color LinearColor{0, 0, 0, 1};
        };

        struct SpotLightData : PointLightData
        {
            math::Vector3 Direction{0, 0, 1};
            f32 InnerCosine = 1;
            f32 OuterCosine = 1;
        };

        void Update(const ecs::ComponentRef<Camera>& camera);
        const DirectionalLightData& GetDirectionalLight() const { return _directionalLight; }
        f32 GetAmbientStrength() const { return _ambientStrength; }
        const Color& GetAmbientColor() const { return _ambientLinearColor; }
        i32 GetPointLightLimit() const { return _pointLightLimit; }
        u64 GetSelectionRevision() const { return _selectionRevision; }
        const std::vector<PointLightData>& GetPointLights() const { return _pointSnapshot; }
        const RendererSettings::DirectionalShadows& GetDirectionalShadows() const { return _directionalShadows; }
        const RendererSettings::SpotShadows& GetSpotShadows() const { return _spotShadows; }
        i32 GetSpotLightLimit() const { return _spotLightLimit; }
        u64 GetSpotSelectionRevision() const { return _spotSelectionRevision; }
        const std::vector<SpotLightData>& GetSpotLights() const { return _spotSnapshot; }

    private:
        void FindAmbientLights();
        void FindDirectionalLight();
        void FindPointLights();
        void BuildSpotSnapshot();
        void BuildSnapshot(const ecs::ComponentRef<Camera>& camera);

        ecs::ComponentRef<AmbientLight> _ambientLight{};
        DirectionalLightData _directionalLight{};
        std::vector<ecs::ComponentRef<PointLight>> _pointLights{};
        std::vector<PointLightData> _pointSnapshot{};
        i32 _pointLightLimit = 0;
        f32 _ambientStrength = 0;
        Color _ambientLinearColor{0, 0, 0, 1};
        u64 _selectionRevision = 0;
        std::vector<SpotLightData> _spotSnapshot{};
        i32 _spotLightLimit = 0;
        RendererSettings::DirectionalShadows _directionalShadows;
        RendererSettings::SpotShadows _spotShadows;
        u64 _spotSelectionRevision = 0;
    };
}
