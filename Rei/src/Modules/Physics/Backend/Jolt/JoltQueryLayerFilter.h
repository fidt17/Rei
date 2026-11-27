#pragma once

#include <optional>

#include "Modules/Physics/Layers/CollisionLayerConfiguration.h"

#ifdef REI_USE_JOLT_CONFIG_HEADER
#include "ReiJoltConfig.h"
#endif
#include <Jolt/Jolt.h>
#include <Jolt/Physics/Collision/ObjectLayer.h>

namespace rei::physics::internal
{
    class QueryLayerFilter final : public JPH::ObjectLayerFilter
    {
    public:
        explicit QueryLayerFilter(const std::optional<u32> mask, const std::optional<u8> excludedLayer = {})
            : _mask(mask), _excludedLayer(excludedLayer) {}

        bool ShouldCollide(const JPH::ObjectLayer layer) const override
        {
            if (!_mask) return layer != _excludedLayer;
            return layer < CollisionLayerConfiguration::SLOT_COUNT && (*_mask & (u32{1} << layer)) != 0;
        }

    private:
        std::optional<u32> _mask;
        std::optional<u8> _excludedLayer;
    };
}
