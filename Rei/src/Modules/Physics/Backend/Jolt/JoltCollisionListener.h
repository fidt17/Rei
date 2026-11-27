#pragma once

#include <algorithm>
#include <compare>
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
    struct ContactShape
    {
        u64 Body;
        u64 Shape = 0;

        auto operator<=>(const ContactShape&) const = default;
    };

    using ColliderPair = std::pair<ContactShape, ContactShape>;

    // The backend runs Jolt with JobSystemSingleThreaded.
    class JoltCollisionListener final : public JPH::ContactListener
    {
    public:
        void OnContactAdded(const JPH::Body& first, const JPH::Body& second, const JPH::ContactManifold& manifold,
            JPH::ContactSettings& settings) override
        {
            if (!settings.mIsSensor) Record(first, second, manifold);
        }

        void OnContactPersisted(const JPH::Body& first, const JPH::Body& second, const JPH::ContactManifold& manifold,
            JPH::ContactSettings& settings) override
        {
            if (!settings.mIsSensor) Record(first, second, manifold);
        }

        std::set<ColliderPair> TakePairs() { return std::exchange(_pairs, {}); }

    private:
        void Record(const JPH::Body& first, const JPH::Body& second, const JPH::ContactManifold& manifold)
        {
            const auto a = first.GetUserData();
            const auto b = second.GetUserData();
            if (a == 0 || b == 0) return;

            const ContactShape firstShape{a, first.GetShape()->GetSubShapeUserData(manifold.mSubShapeID1)};
            const ContactShape secondShape{b, second.GetShape()->GetSubShapeUserData(manifold.mSubShapeID2)};
            _pairs.emplace((std::min)(firstShape, secondShape), (std::max)(firstShape, secondShape));
        }

        std::set<ColliderPair> _pairs;
    };
}
