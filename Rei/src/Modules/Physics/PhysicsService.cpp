#include "pch.h"
#include "PhysicsService.h"

#include <cmath>
#include <utility>

#include "Backend/IPhysicsBackend.h"
#include "Backend/Jolt/JoltPhysicsBackend.h"

namespace rei::physics
{
    namespace
    {
        bool IsFinite(const math::Vector3& value)
        {
            return std::isfinite(value.x) && std::isfinite(value.y) && std::isfinite(value.z);
        }

        bool IsValidTransform(const BodyTransform& transform)
        {
            constexpr f32 UNIT_ROTATION_TOLERANCE = 1e-6f;
            const f32 lengthSquared = glm::dot(transform.Rotation, transform.Rotation);
            return IsFinite(transform.Position) && std::abs(lengthSquared - 1.0f) <= UNIT_ROTATION_TOLERANCE;
        }
    }

    PhysicsService::PhysicsService(const PhysicsSettings& settings) : _backend(internal::CreateJoltPhysicsBackend(settings))
    {
    }

    PhysicsService::PhysicsService(std::unique_ptr<internal::IPhysicsBackend> backend) : _backend(std::move(backend))
    {
    }

    PhysicsService::~PhysicsService() = default;

    BodyHandle PhysicsService::AddStaticBox(const StaticBoxSettings& settings)
    {
        if (_nextBodyId == 0 || !IsValidTransform(settings.Transform)) return {};
        const auto& halfExtents = settings.HalfExtents;
        if (!IsFinite(halfExtents) || halfExtents.x <= 0 || halfExtents.y <= 0 || halfExtents.z <= 0) return {};

        const BodyHandle body{_nextBodyId};
        if (_backend->AddStaticBox(body, settings) != internal::BodyOperationStatus::Success) return {};

        ++_nextBodyId;
        return body;
    }

    bool PhysicsService::SetBodyTransform(const BodyHandle body, const BodyTransform& transform)
    {
        if (!IsValidTransform(transform)) return false;
        return _backend->SetBodyTransform(body, transform) == internal::BodyOperationStatus::Success;
    }

    bool PhysicsService::RemoveBody(const BodyHandle body)
    {
        return _backend->RemoveBody(body) == internal::BodyOperationStatus::Success;
    }

    std::optional<RaycastHit> PhysicsService::Raycast(const math::Ray& ray, const f32 maxDistance) const
    {
        if (!std::isfinite(maxDistance) || maxDistance <= 0.0f) return std::nullopt;
        if (!IsFinite(ray.Origin) || !IsFinite(ray.Direction)) return std::nullopt;

        const auto& direction = ray.Direction;
        const f64 length = std::hypot(static_cast<f64>(direction.x), direction.y, direction.z);
        if (length == 0.0) return std::nullopt;

        const math::Vector3 unitDirection{
            static_cast<f32>(direction.x / length),
            static_cast<f32>(direction.y / length),
            static_cast<f32>(direction.z / length)
        };
        return _backend->Raycast({ray.Origin, unitDirection}, maxDistance);
    }
}
