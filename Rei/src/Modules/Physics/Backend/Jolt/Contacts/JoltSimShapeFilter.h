#pragma once

#include "../JoltColliderMaterial.h"

#include <Jolt/Physics/Body/Body.h>
#include <Jolt/Physics/Collision/ObjectLayer.h>
#include <Jolt/Physics/Collision/SimShapeFilter.h>

namespace rei::physics::internal
{
    class JoltSimShapeFilter final : public JPH::SimShapeFilter
    {
    public:
        explicit JoltSimShapeFilter(const JPH::ObjectLayerPairFilter& layers) : _layers(layers) {}

        bool ShouldCollide(const JPH::Body& first, const JPH::Shape* firstShape, const JPH::SubShapeID&,
            const JPH::Body& second, const JPH::Shape* secondShape, const JPH::SubShapeID&) const override
        {
            const auto* firstMaterial = JoltColliderMaterial::FindLeaf(*firstShape);
            const auto* secondMaterial = JoltColliderMaterial::FindLeaf(*secondShape);
            return _layers.ShouldCollide(firstMaterial ? firstMaterial->GetLayer() : first.GetObjectLayer(),
                secondMaterial ? secondMaterial->GetLayer() : second.GetObjectLayer());
        }

    private:
        const JPH::ObjectLayerPairFilter& _layers;
    };
}
