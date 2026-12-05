#pragma once
#include <Core.h>
#include <Engine/Engine.h>
#include <rei_behaviours/render/light/SpotLight.h>
#include "SpotLightProbeData.h"

namespace rei::testing
{
    class SpotLightProbe final : public Behaviour
    {
        BEHAVIOUR_BODY(SpotLightProbe)

        SERIALIZE assets::AssetRef<SpotLightProbeData> _output;
        SERIALIZE ecs::ComponentRef<render::SpotLight> _light;

    public:
        void Update() override
        {
            if (!_output.IsLoaded() || _light.IsNull()) return;
            const auto& light = _light.Get();
            _output->Strength = light.GetStrength();
            _output->Range = light.GetRange();
            _output->InnerAngle = light.GetInnerAngle();
            _output->OuterAngle = light.GetOuterAngle();
            _output->Color = light.GetColor();
            _output->Direction = light.GetWorldDirection();
            _output->Position = light.GetTransform().GetWorldPosition();
            const auto& profile = GetEngine().GetProjectRendererSettings();
            _output->MaxSpotLights = profile.IsLoaded() ? profile->GetMaxSpotLights() : render::RendererSettings::Fallback().GetMaxSpotLights();
            ++_output->Samples;
        }
    };
}
