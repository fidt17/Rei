#include "pch.h"
#include "ApplyPhysicsTransformsSystem.h"

#include "Common/Profiling/ProfileMarkers.h"
#include "Common/Transform/TransformChangedTag.h"
#include "Engine/Services.h"
#include "Modules/Physics/PhysicsSimulation.h"
#include "rei_behaviours/transformation/Transform.h"

namespace rei::physics
{
    void ApplyPhysicsTransformsSystem::OnUpdate()
    {
        REI_PROFILE_SCOPE(profiling::markers::PHYSICS_APPLY_TRANSFORMS.Id);
        const auto& physics = internal::GetPhysicsSimulation();
        const auto bodies = physics.GetSyncContext().GetDynamicBodiesInHierarchyOrder();
        if (bodies.empty()) return;

        for (const auto& body : bodies)
        {
            const auto entity = body.Entity;
            const auto pose = physics.GetBodyTransform(body.Handle);
            if (!pose) continue;

            auto& transform = GET(entity, Transform);
            if (!transform.SetWorldPositionAndRotation(pose->Position, pose->Rotation)) continue;
            if (HAS(entity, TransformChangedTag)) GET(entity, TransformChangedTag).FromPhysics = true;
        }
    }
}
