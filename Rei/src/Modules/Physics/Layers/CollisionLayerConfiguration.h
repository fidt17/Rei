#pragma once

#include <array>
#include <initializer_list>
#include <string>
#include <string_view>

#include "Common/Primitives.h"

namespace rei::physics
{
    namespace internal { class IPhysicsBackend; }

    class CollisionLayerConfiguration
    {
    public:
        static constexpr u32 SLOT_COUNT = 32;
        static constexpr u8 IGNORE_RAYCAST_LAYER = 2;
        static constexpr u8 FIRST_USER_LAYER = 8;

        bool Configure(std::string_view rules, internal::IPhysicsBackend& backend);
        u8 Resolve(i32 id) const;
        u32 BuildMask(std::initializer_list<std::string_view> layerNames) const;

    private:
        std::array<std::string, SLOT_COUNT> _names{"Default", "TransparentFX", "Ignore Raycast", "", "Water", "UI"};
        bool _configured = false;
    };
}
