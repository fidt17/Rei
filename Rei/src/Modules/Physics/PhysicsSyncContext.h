#pragma once

#include <algorithm>
#include <cstddef>
#include <span>
#include <vector>

#include "Bodies/BodyHandle.h"
#include "Ecs/Entity.h"

namespace rei::physics
{
    class PhysicsSyncContext
    {
    public:
        struct DynamicBody
        {
            ecs::Entity Entity;
            BodyHandle Handle;
            std::size_t Depth;
        };

        void ClearDynamicBodies() { _dynamicBodies.clear(); }

        void AddDynamicBody(const ecs::Entity entity, const BodyHandle handle, const std::size_t depth)
        {
            _dynamicBodies.push_back({entity, handle, depth});
        }

        void SortDynamicBodies()
        {
            std::ranges::sort(_dynamicBodies, {}, &DynamicBody::Depth);
        }

        std::span<const DynamicBody> GetDynamicBodiesInHierarchyOrder() const { return _dynamicBodies; }

    private:
        std::vector<DynamicBody> _dynamicBodies;
    };
}
