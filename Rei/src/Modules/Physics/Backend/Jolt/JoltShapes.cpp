#include "pch.h"
#include "JoltPhysicsBackendImpl.h"

#include "JoltConversions.h"

#include <Jolt/Physics/Body/BodyLock.h>
#include <Jolt/Physics/Collision/Shape/BoxShape.h>
#include <Jolt/Physics/Collision/Shape/CapsuleShape.h>
#include <Jolt/Physics/Collision/Shape/RotatedTranslatedShape.h>
#include <Jolt/Physics/Collision/Shape/SphereShape.h>

namespace rei::physics::internal
{
    BodyOperationStatus JoltPhysicsBackend::SetBoxShape(const BodyHandle body, const math::Vector3& halfExtents,
        const std::optional<math::Vector3>& center)
    {
        const auto entry = _bodies.find(body.BodyId);
        if (entry == _bodies.end()) return BodyOperationStatus::InvalidHandle;

        const auto offset = center.value_or(FromJoltVector(
            _world.GetBodyInterface().GetShape(entry->second.Id)->GetCenterOfMass()));
        return ReplaceShape(body, entry->second, BoxShape{halfExtents, offset});
    }

    BodyOperationStatus JoltPhysicsBackend::SetBodyShape(const BodyHandle body, const BodyShape& geometry)
    {
        const auto entry = _bodies.find(body.BodyId);
        if (entry == _bodies.end()) return BodyOperationStatus::InvalidHandle;
        return ReplaceShape(body, entry->second, geometry);
    }

    BodyOperationStatus JoltPhysicsBackend::SetBodyMass(const BodyHandle body, const f32 mass)
    {
        const auto entry = _bodies.find(body.BodyId);
        if (entry == _bodies.end()) return BodyOperationStatus::InvalidHandle;

        return ApplyMass(entry->second, mass);
    }

    BodyOperationStatus JoltPhysicsBackend::ApplyMass(Body& body, const f32 mass)
    {
        const JPH::BodyLockWrite lock(_world.GetBodyLockInterface(), body.Id);
        if (!lock.Succeeded() || !lock.GetBody().IsDynamic()) return BodyOperationStatus::BackendFailure;

        lock.GetBody().GetMotionProperties()->ScaleToMass(mass);
        body.Mass = mass;
        return BodyOperationStatus::Success;
    }

    BodyOperationStatus JoltPhysicsBackend::ReplaceShape(const BodyHandle body, Body& native, const BodyShape& geometry)
    {
        const auto shape = CreateShape(geometry);
        if (shape.HasError()) return BodyOperationStatus::BackendFailure;
        _world.GetBodyInterface().SetShape(native.Id, shape.Get().GetPtr(), true, JPH::EActivation::Activate);
        _movedBodies.insert(body.BodyId);
        if (native.Mass) return ApplyMass(native, *native.Mass);
        return BodyOperationStatus::Success;
    }

    JPH::ShapeSettings::ShapeResult JoltPhysicsBackend::CreateShape(const BodyShape& geometry)
    {
        return std::visit([](const auto& shape)
        {
            auto result = CreateCenteredShape(shape);
            const auto center = ToJoltVector(shape.Center);
            if (result.HasError() || center == JPH::Vec3::sZero()) return result;
            return JPH::RotatedTranslatedShapeSettings(center, JPH::Quat::sIdentity(), result.Get().GetPtr()).Create();
        }, geometry);
    }

    JPH::ShapeSettings::ShapeResult JoltPhysicsBackend::CreateCenteredShape(const BoxShape& shape)
    {
        return JPH::BoxShapeSettings(ToJoltVector(shape.HalfExtents), 0.0f).Create();
    }

    JPH::ShapeSettings::ShapeResult JoltPhysicsBackend::CreateCenteredShape(const SphereShape& shape)
    {
        return JPH::SphereShapeSettings(shape.Radius).Create();
    }

    JPH::ShapeSettings::ShapeResult JoltPhysicsBackend::CreateCenteredShape(const CapsuleShape& shape)
    {
        if (shape.CylinderHalfHeight == 0) return JPH::SphereShapeSettings(shape.Radius).Create();
        return JPH::CapsuleShapeSettings(shape.CylinderHalfHeight, shape.Radius).Create();
    }
}
