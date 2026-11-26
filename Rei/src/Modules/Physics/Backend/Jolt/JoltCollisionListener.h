#pragma once

#include <algorithm>
#include <set>
#include <utility>

#ifdef REI_USE_JOLT_CONFIG_HEADER
#include "ReiJoltConfig.h"
#endif
#include <Jolt/Jolt.h>
#include <Jolt/Physics/Body/Body.h>
#include <Jolt/Physics/Collision/ContactListener.h>

namespace rei::physics::internal
{
    using ColliderPair = std::pair<u64, u64>;

    // The backend runs Jolt with JobSystemSingleThreaded.
    class JoltCollisionListener final : public JPH::ContactListener
    {
    public:
        void OnContactAdded(const JPH::Body& first, const JPH::Body& second, const JPH::ContactManifold&,
            JPH::ContactSettings& settings) override
        {
            Record(first, second, settings);
        }

        void OnContactPersisted(const JPH::Body& first, const JPH::Body& second, const JPH::ContactManifold&,
            JPH::ContactSettings& settings) override
        {
            Record(first, second, settings);
        }

        std::set<ColliderPair> TakePairs() { return std::exchange(_pairs, {}); }

    private:
        void Record(const JPH::Body& first, const JPH::Body& second, const JPH::ContactSettings& settings)
        {
            if (settings.mIsSensor) return;
            const auto a = first.GetUserData();
            const auto b = second.GetUserData();
            if (a != 0 && b != 0) _pairs.emplace((std::min)(a, b), (std::max)(a, b));
        }

        std::set<ColliderPair> _pairs;
    };
}
