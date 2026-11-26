#include "pch.h"
#include "PhysicsService.h"

#include <cmath>
#include <utility>

#include "Backend/IPhysicsBackend.h"
#include "Backend/Jolt/JoltPhysicsBackend.h"
#include "Bodies/StaticBoxSettings.h"
#include "Common/Profiling/ProfileMarkers.h"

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

        bool IsValidHalfExtents(const math::Vector3& extents)
        {
            return IsFinite(extents) && extents.x > 0 && extents.y > 0 && extents.z > 0;
        }

        bool IsValidShape(const BodyShape& shape)
        {
            if (const auto* box = std::get_if<BoxShape>(&shape))
                return IsValidHalfExtents(box->HalfExtents) && IsFinite(box->Center);
            const auto& sphere = std::get<SphereShape>(shape);
            return std::isfinite(sphere.Radius) && sphere.Radius > 0 && IsFinite(sphere.Center);
        }

        bool IsValidMaterial(const PhysicsMaterialProperties& material)
        {
            return std::isfinite(material.Friction) && material.Friction >= 0.0f &&
                material.Bounciness >= 0.0f && material.Bounciness <= 1.0f;
        }

        bool IsValidMass(const f32 mass)
        {
            return std::isnormal(mass) && mass > 0.0f;
        }

        bool IsNonZeroAndFinite(const math::Vector3& vector)
        {
            return IsFinite(vector) && (vector.x != 0.0f || vector.y != 0.0f || vector.z != 0.0f);
        }

        bool IsValidTimedVector(const math::Vector3& vector, const f32 durationSeconds)
        {
            return IsNonZeroAndFinite(vector) && std::isfinite(durationSeconds) && durationSeconds > 0.0f;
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
        return AddBox(settings.Transform, settings.HalfExtents, BodyMotion::Static, settings.Layer);
    }

    BodyHandle PhysicsService::AddBox(const BodyTransform& transform, const math::Vector3& halfExtents, const BodyMotion motion, const u8 layer)
    {
        return AddBox(transform, halfExtents, {0.0f, 0.0f, 0.0f}, motion, layer);
    }

    BodyHandle PhysicsService::AddBox(const BodyTransform& transform, const math::Vector3& halfExtents,
        const math::Vector3& center, const BodyMotion motion, const u8 layer)
    {
        return AddBox(transform, halfExtents, center, motion, PhysicsMaterialProperties{}, layer);
    }

    BodyHandle PhysicsService::AddBox(const BodyTransform& transform, const math::Vector3& halfExtents,
        const math::Vector3& center, const BodyMotion motion, const PhysicsMaterialProperties& material, const u8 layer)
    {
        return AddBox(transform, halfExtents, center, motion, material, layer, std::nullopt);
    }

    BodyHandle PhysicsService::AddBox(const BodyTransform& transform, const math::Vector3& halfExtents,
        const math::Vector3& center, const BodyMotion motion, const PhysicsMaterialProperties& material, const u8 layer,
        std::optional<f32> mass, const bool isTrigger)
    {
        return AddBody(transform, BoxShape{halfExtents, center}, motion, material, layer, mass, isTrigger);
    }

    BodyHandle PhysicsService::AddBody(const BodyTransform& transform, const BodyShape& shape, const BodyMotion motion,
        const PhysicsMaterialProperties& material, const u8 layer, std::optional<f32> mass, const bool isTrigger)
    {
        if (_nextBodyId == 0 || !IsValidTransform(transform) || !IsValidShape(shape)) return {};
        if (motion != BodyMotion::Static && motion != BodyMotion::Dynamic) return {};
        if (!IsValidMaterial(material)) return {};
        if (motion == BodyMotion::Static) mass.reset();
        if (mass && !IsValidMass(*mass)) return {};

        const BodyHandle body{_nextBodyId};
        if (_backend->AddBody(body, transform, shape, motion, layer, material, mass, isTrigger) != internal::BodyOperationStatus::Success)
            return {};

        ++_nextBodyId;
        return body;
    }

    std::optional<BodyTransform> PhysicsService::GetBodyTransform(const BodyHandle body) const
    {
        return _backend->GetBodyTransform(body);
    }

    std::optional<BodyVelocity> PhysicsService::GetBodyVelocity(const BodyHandle body) const
    {
        return _backend->GetBodyVelocity(body);
    }

    bool PhysicsService::SetBodyVelocity(const BodyHandle body, const BodyVelocity& velocity)
    {
        if (!IsFinite(velocity.Linear) || !IsFinite(velocity.Angular)) return false;
        return _backend->SetBodyVelocity(body, velocity) == internal::BodyOperationStatus::Success;
    }

    bool PhysicsService::SetBodyTrigger(const BodyHandle body, const bool isTrigger)
    {
        return _backend->SetBodyTrigger(body, isTrigger) == internal::BodyOperationStatus::Success;
    }

    bool PhysicsService::SetBodyTransform(const BodyHandle body, const BodyTransform& transform)
    {
        if (!IsValidTransform(transform)) return false;
        return _backend->SetBodyTransform(body, transform) == internal::BodyOperationStatus::Success;
    }

    bool PhysicsService::SetBodyMaterial(const BodyHandle body, const PhysicsMaterialProperties& material)
    {
        if (!IsValidMaterial(material)) return false;
        return _backend->SetBodyMaterial(body, material) == internal::BodyOperationStatus::Success;
    }

    bool PhysicsService::SetBodyMass(const BodyHandle body, const f32 mass)
    {
        if (!IsValidMass(mass)) return false;
        return _backend->SetBodyMass(body, mass) == internal::BodyOperationStatus::Success;
    }

    bool PhysicsService::ApplyImpulse(const BodyHandle body, const math::Vector3& impulse)
    {
        if (!IsNonZeroAndFinite(impulse)) return false;
        return _backend->ApplyImpulse(body, impulse, std::nullopt) == internal::BodyOperationStatus::Success;
    }

    bool PhysicsService::ApplyImpulse(const BodyHandle body, const math::Vector3& impulse, const math::Vector3& worldPoint)
    {
        if (!IsNonZeroAndFinite(impulse) || !IsFinite(worldPoint)) return false;
        return _backend->ApplyImpulse(body, impulse, worldPoint) == internal::BodyOperationStatus::Success;
    }

    bool PhysicsService::ApplyAngularImpulse(const BodyHandle body, const math::Vector3& impulse)
    {
        if (!IsNonZeroAndFinite(impulse)) return false;
        return _backend->ApplyAngularImpulse(body, impulse) == internal::BodyOperationStatus::Success;
    }

    bool PhysicsService::ApplyForce(const BodyHandle body, const math::Vector3& force, const f32 durationSeconds)
    {
        if (!IsValidTimedVector(force, durationSeconds)) return false;
        return _backend->ApplyForce(body, force, durationSeconds, std::nullopt) == internal::BodyOperationStatus::Success;
    }

    bool PhysicsService::ApplyForce(const BodyHandle body, const math::Vector3& force, const math::Vector3& worldPoint, const f32 durationSeconds)
    {
        if (!IsValidTimedVector(force, durationSeconds) || !IsFinite(worldPoint)) return false;
        return _backend->ApplyForce(body, force, durationSeconds, worldPoint) == internal::BodyOperationStatus::Success;
    }

    bool PhysicsService::ApplyTorque(const BodyHandle body, const math::Vector3& torque, const f32 durationSeconds)
    {
        if (!IsValidTimedVector(torque, durationSeconds)) return false;
        return _backend->ApplyTorque(body, torque, durationSeconds) == internal::BodyOperationStatus::Success;
    }

    bool PhysicsService::ResetBodyMotion(const BodyHandle body)
    {
        return _backend->ResetBodyMotion(body) == internal::BodyOperationStatus::Success;
    }

    bool PhysicsService::SetBoxHalfExtents(const BodyHandle body, const math::Vector3& halfExtents)
    {
        if (!IsValidHalfExtents(halfExtents)) return false;
        return _backend->SetBoxShape(body, halfExtents, std::nullopt) == internal::BodyOperationStatus::Success;
    }

    bool PhysicsService::SetBoxShape(const BodyHandle body, const math::Vector3& halfExtents, const math::Vector3& center)
    {
        return SetBodyShape(body, BoxShape{halfExtents, center});
    }

    bool PhysicsService::SetBodyShape(const BodyHandle body, const BodyShape& shape)
    {
        if (!IsValidShape(shape)) return false;
        return _backend->SetBodyShape(body, shape) == internal::BodyOperationStatus::Success;
    }

    bool PhysicsService::RemoveBody(const BodyHandle body)
    {
        if (_backend->RemoveBody(body) != internal::BodyOperationStatus::Success) return false;
        _syncContext.RetireCollider(body);
        return true;
    }

    std::vector<ColliderEvent> PhysicsService::DrainColliderEvents()
    {
        return _backend->DrainColliderEvents();
    }

    bool PhysicsService::Step(const f32 deltaSeconds)
    {
        if (!std::isfinite(deltaSeconds) || deltaSeconds <= 0.0f) return false;
        REI_PROFILE_SCOPE(profiling::markers::PHYSICS_STEP.Id);
        return _backend->Step(deltaSeconds);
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
