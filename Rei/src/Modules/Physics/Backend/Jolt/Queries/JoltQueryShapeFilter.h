#pragma once

#include "JoltQueryLayerFilter.h"
#include "../JoltColliderMaterial.h"

#include <Jolt/Physics/Collision/ShapeFilter.h>

namespace rei::physics::internal
{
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
