#pragma once

#include "Core.h"
#include "Modules/Physics/PhysicsSettings.h"

namespace rei::physics
{
    class PhysicsProjectSettings
    {
        DATA_ASSET_BODY(PhysicsProjectSettings)

        HIDE_IN_EDITOR SERIALIZE std::string _rules;
        HIDE_IN_EDITOR SERIALIZE f32 _gravityX = 0.0f;
        HIDE_IN_EDITOR SERIALIZE f32 _gravityY = -9.81f;
        HIDE_IN_EDITOR SERIALIZE f32 _gravityZ = 0.0f;
        HIDE_IN_EDITOR SERIALIZE i32 _stepsPerSecond = 60;
        HIDE_IN_EDITOR SERIALIZE i32 _maxStepsPerFrame = 4;
        HIDE_IN_EDITOR SERIALIZE i32 _maxBodies = 1024;

    public:
        PhysicsSettings GetSettings() const
        {
            return {
                .MaxBodies = static_cast<u32>(_maxBodies),
                .Gravity = {_gravityX, _gravityY, _gravityZ},
                .StepsPerSecond = static_cast<u32>(_stepsPerSecond),
                .MaxStepsPerFrame = static_cast<u32>(_maxStepsPerFrame)
            };
        }

        const std::string& GetRules() const { return _rules; }
    };
}
