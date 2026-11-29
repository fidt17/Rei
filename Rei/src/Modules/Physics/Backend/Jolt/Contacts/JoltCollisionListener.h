#pragma once

#include <algorithm>
#include <compare>
#include <cmath>
#include <set>
#include <utility>

#ifdef REI_USE_JOLT_CONFIG_HEADER
#include "ReiJoltConfig.h"
#endif
#include <Jolt/Jolt.h>
#include <Jolt/Physics/Body/Body.h>
#include <Jolt/Physics/Collision/ContactListener.h>

#include "../JoltColliderMaterial.h"
#include "Common/Profiling/ProfileMarkers.h"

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
            if (!settings.mIsSensor) Record(first, second, manifold, settings);
        }

        void OnContactPersisted(const JPH::Body& first, const JPH::Body& second, const JPH::ContactManifold& manifold,
            JPH::ContactSettings& settings) override
        {
            if (!settings.mIsSensor) Record(first, second, manifold, settings);
        }

        std::set<ColliderPair> TakePairs() { return std::exchange(_pairs, {}); }

    private:
        void Record(const JPH::Body& first, const JPH::Body& second, const JPH::ContactManifold& manifold, JPH::ContactSettings& settings)
        {
            const profiling::Scope contactScope(profiling::markers::PHYSICS_CONTACT_CALLBACK.Id);
            const auto material = [](const JPH::Body& body, const JPH::SubShapeID& id)
            {
                const auto* shape = JoltColliderMaterial::Find(*body.GetShape(), id);
                if (shape && shape->GetProperties()) return *shape->GetProperties();
                return PhysicsMaterialProperties{body.GetFriction(), body.GetRestitution()};
            };
            const auto firstMaterial = material(first, manifold.mSubShapeID1);
            const auto secondMaterial = material(second, manifold.mSubShapeID2);
            settings.mCombinedFriction = std::sqrt(firstMaterial.Friction * secondMaterial.Friction);
            settings.mCombinedRestitution = (std::max)(firstMaterial.Bounciness, secondMaterial.Bounciness);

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
