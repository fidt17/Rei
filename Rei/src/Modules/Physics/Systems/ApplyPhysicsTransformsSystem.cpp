#include "pch.h"
#include "ApplyPhysicsTransformsSystem.h"

#include "Common/Transform/TransformChangedTag.h"
#include "Engine/Services.h"
#include "Modules/Physics/PhysicsService.h"
#include "Modules/Physics/PhysicsSyncContext.h"
#include "rei_behaviours/transformation/Transform.h"

namespace rei::physics
{
    ApplyPhysicsTransformsSystem::ApplyPhysicsTransformsSystem(const std::shared_ptr<ecs::World>& world,
        const std::shared_ptr<PhysicsSyncContext>& context) : System(world), _context(context)
    {
    }

    void ApplyPhysicsTransformsSystem::OnUpdate()
    {
        const auto bodies = _context->GetDynamicBodiesInHierarchyOrder();
        if (bodies.empty()) return;

        const auto& physics = GetPhysics();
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
