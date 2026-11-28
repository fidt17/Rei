#pragma once

#include <optional>

#include "JoltColliderMaterial.h"
#include "Modules/Physics/Layers/CollisionLayerConfiguration.h"

#ifdef REI_USE_JOLT_CONFIG_HEADER
#include "ReiJoltConfig.h"
#endif
#include <Jolt/Jolt.h>
#include <Jolt/Physics/Collision/ObjectLayer.h>
#include <Jolt/Physics/Collision/ShapeFilter.h>

namespace rei::physics::internal
{
    class QueryLayerFilter final : public JPH::ObjectLayerFilter
    {
    public:
        explicit QueryLayerFilter(const std::optional<u32> mask, const JPH::ObjectLayer compoundLayer, const std::optional<u8> excludedLayer = {})
            : _mask(mask), _compoundLayer(compoundLayer), _excludedLayer(excludedLayer) {}

        bool ShouldCollide(const JPH::ObjectLayer layer) const override
        {
            if (layer == _compoundLayer) return true;
            if (!_mask) return layer != _excludedLayer;
            return layer < CollisionLayerConfiguration::SLOT_COUNT && (*_mask & (u32{1} << layer)) != 0;
        }

    private:
        std::optional<u32> _mask;
        JPH::ObjectLayer _compoundLayer;
        std::optional<u8> _excludedLayer;
    };

    class JoltQueryShapeFilter final : public JPH::ShapeFilter
    {
    public:
        explicit JoltQueryShapeFilter(const QueryLayerFilter& layers) : _layers(layers) {}

        bool ShouldCollide(const JPH::Shape* target, const JPH::SubShapeID&) const override
        {
            const auto* material = JoltColliderMaterial::FindLeaf(*target);
            return !material || _layers.ShouldCollide(material->GetLayer());
        }

        bool ShouldCollide(const JPH::Shape*, const JPH::SubShapeID&, const JPH::Shape* target,
            const JPH::SubShapeID& targetId) const override
        {
            return ShouldCollide(target, targetId);
        }

    private:
        const QueryLayerFilter& _layers;
    };
}
