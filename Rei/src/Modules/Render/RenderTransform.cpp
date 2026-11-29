#include "pch.h"
#include "RenderTransform.h"

#include "glm/gtc/matrix_transform.hpp"
#include "Common/Profiling/ProfileMarkers.h"
#include "Modules/Physics/PhysicsSimulation.h"
#include "rei_behaviours/physics/PhysicsBody.h"
#include "rei_behaviours/transformation/Transform.h"

namespace rei::render
{
    std::optional<glm::mat4> GetRenderOffset(const Transform& transform)
    {
        const auto* physics = physics::internal::TryGetPhysicsSimulation();
        if (!physics || !physics->HasRenderPoses()) return std::nullopt;

        ECS_WORLD(GetInternalWorld());
        for (auto current = &transform; current; )
        {
            const auto entity = current->GetEntity();
            if (!IS_ALIVE(entity)) break;
            if (const auto pose = physics->GetRenderPose(entity))
            {
                const auto rotation = pose->Rotation * glm::conjugate(current->GetWorldRotation());
                return glm::translate(glm::mat4(1), glm::vec3(pose->Position)) * glm::mat4_cast(rotation) *
                    glm::translate(glm::mat4(1), -glm::vec3(current->GetWorldPosition()));
            }
            if (HAS(entity, physics::PhysicsBody))
            {
                const auto& body = GET(entity, physics::PhysicsBody);
                if (body.IsEnabled() && body.GetMotion() != physics::BodyMotion::Static) break;
            }
            const auto parent = current->GetParent();
            current = IS_ALIVE(parent) && HAS(parent, Transform) ? &GET(parent, Transform) : nullptr;
        }
        return std::nullopt;
    }

    glm::mat4 GetRenderModelMatrix(const Transform& transform)
    {
        REI_PROFILE_SCOPE(profiling::markers::MODEL_MATRIX.Id);
        const auto world = transform.CalculateWorldModelMatrix();
        const auto offset = GetRenderOffset(transform);
        return offset ? *offset * world : world;
    }
}
