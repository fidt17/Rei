#pragma once
#include "Modules/Render/Color/Color.h"

namespace rei::render
{
    class DirectionalLight : public Behaviour
    {
    private:
        BEHAVIOUR_BODY(DirectionalLight)

        SERIALIZE f32 _strength = 1;
        SERIALIZE Color _color;
        SERIALIZE bool _castShadows = false;

    public:
        REI_API void OnGizmosSelected() override;
        REI_API f32 GetStrength() const;
        REI_API math::Vector3 GetWorldDirection() const;
        Color GetColor() const { return _color; }
        bool GetCastShadows() const { return _castShadows; }

        void SetStrength(f32 strength) { _strength = strength; }
        void SetColor(Color color) { _color = color; }
        void SetCastShadows(bool castShadows) { _castShadows = castShadows; }
    };
}
EXPORT_COMPONENT(rei::render::DirectionalLight)
