#pragma once

#include <bitset>
#include <string_view>

#include "Common/Primitives.h"

namespace rei::physics
{
    namespace internal { class IPhysicsBackend; }

    class CollisionLayerConfiguration
    {
    public:
        static constexpr u32 SLOT_COUNT = 32;
        static constexpr u8 FIRST_USER_LAYER = 8;

        bool Configure(std::string_view rules, internal::IPhysicsBackend& backend);
        u8 Resolve(i32 id) const;

    private:
        // Default, TransparentFX, Ignore Raycast, Water and UI.
        static constexpr u32 BUILT_IN_MASK = 0x37;
        std::bitset<SLOT_COUNT> _layers{BUILT_IN_MASK};
        bool _configured = false;
    };
}
