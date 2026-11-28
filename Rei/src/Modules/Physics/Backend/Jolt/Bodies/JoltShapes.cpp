#include "pch.h"
#include "../JoltPhysicsBackendImpl.h"

#include "../JoltConversions.h"
#include "../JoltColliderMaterial.h"

#include <Jolt/Physics/Body/BodyLock.h>
#include <Jolt/Physics/Collision/Shape/BoxShape.h>
#include <Jolt/Physics/Collision/Shape/CapsuleShape.h>
#include <Jolt/Physics/Collision/Shape/ConvexShape.h>
#include <Jolt/Physics/Collision/Shape/EmptyShape.h>
#include <Jolt/Physics/Collision/Shape/RotatedTranslatedShape.h>
#include <Jolt/Physics/Collision/Shape/SphereShape.h>
#include <Jolt/Physics/Collision/Shape/StaticCompoundShape.h>

#include <type_traits>

namespace rei::physics::internal
{
    namespace
    {
        void SetMassProperties(JPH::Body& body, const JPH::EAllowedDOFs axes, const std::optional<f32> mass)
        {
            auto properties = body.GetShape()->GetMassProperties();
            if (mass) properties.ScaleToMass(*mass);
            body.GetMotionProperties()->SetMassProperties(axes, properties);
        }
    }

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

        auto& native = lock.GetBody();
        SetMassProperties(native, native.GetMotionProperties()->GetAllowedDOFs(), mass);
        body.Mass = mass;
        return BodyOperationStatus::Success;
    }

    bool JoltPhysicsBackend::ApplyAxisLocks(JPH::Body& native, const Body& body, const BodyMotionProperties& properties)
    {
        using JPH::EAllowedDOFs;
        auto axes = EAllowedDOFs::All;
        if (properties.LockPosition.X) axes &= ~EAllowedDOFs::TranslationX;
        if (properties.LockPosition.Y) axes &= ~EAllowedDOFs::TranslationY;
        if (properties.LockPosition.Z) axes &= ~EAllowedDOFs::TranslationZ;
        if (properties.LockRotation.X) axes &= ~EAllowedDOFs::RotationX;
        if (properties.LockRotation.Y) axes &= ~EAllowedDOFs::RotationY;
        if (properties.LockRotation.Z) axes &= ~EAllowedDOFs::RotationZ;

        auto& motion = *native.GetMotionProperties();
        if (motion.GetAllowedDOFs() == axes) return false;
        SetMassProperties(native, axes, body.Mass);
        motion.SetLinearVelocity(motion.GetLinearVelocity());
        motion.SetAngularVelocity(motion.GetAngularVelocity());
        return true;
    }

    BodyOperationStatus JoltPhysicsBackend::ReplaceShape(const BodyHandle body, Body& native, const BodyShape& geometry)
    {
        auto& bodies = _world.GetBodyInterface();
        const bool wasCompound = native.CompoundLayer != nullptr;
        const auto* compound = std::get_if<CompoundShape>(&geometry);
        auto layer = native.CompoundLayer;
        if (compound && !layer) layer = std::make_shared<u8>(static_cast<u8>(bodies.GetObjectLayer(native.Id)));
        const auto shape = CreateShape(geometry, layer);
        if (shape.HasError()) return BodyOperationStatus::BackendFailure;
        if (native.ContinuousCollisionDetection) ApplyMotionQuality(native, *shape.Get());
        if (wasCompound != (compound != nullptr))
        {
            bodies.SetUseManifoldReduction(native.Id, compound == nullptr);
            bodies.SetObjectLayer(native.Id, compound ? static_cast<JPH::ObjectLayer>(_objectLayerCount) : *layer);
        }
        native.CompoundLayer = compound ? layer : nullptr;
        bodies.SetShape(native.Id, shape.Get().GetPtr(), true, JPH::EActivation::Activate);
        if (wasCompound) RemoveMissingShapePairs(body, compound);
        _movedBodies.insert(body.BodyId);
        if (native.Mass) return ApplyMass(native, *native.Mass);
        return BodyOperationStatus::Success;
    }

    JPH::ShapeSettings::ShapeResult JoltPhysicsBackend::CreateShape(const BodyShape& geometry, const std::shared_ptr<u8>& compoundLayer)
    {
        return std::visit([&](const auto& shape)
        {
            if constexpr (std::is_same_v<std::decay_t<decltype(shape)>, CompoundShape>)
            {
                return CreateCompoundShape(shape, compoundLayer);
            }
            else
            {
                auto result = CreateCenteredShape(shape);
                const auto center = ToJoltVector(shape.Center);
                if (result.HasError() || center == JPH::Vec3::sZero()) return result;
                return JPH::RotatedTranslatedShapeSettings(center, JPH::Quat::sIdentity(), result.Get().GetPtr()).Create();
            }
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

    JPH::ShapeSettings::ShapeResult JoltPhysicsBackend::CreateCompoundShape(const CompoundShape& shape, const std::shared_ptr<u8>& layer)
    {
        if (shape.Children.empty()) return JPH::EmptyShapeSettings().Create();

        JPH::StaticCompoundShapeSettings settings;
        for (const auto& child : shape.Children)
        {
            const auto result = std::visit([&](const auto& primitive)
            {
                auto centered = CreateCenteredShape(primitive);
                if (!centered.HasError())
                {
                    const auto rotation = ToJoltRotation(child.Rotation);
                    const auto position = ToJoltVector(child.Position) + rotation * ToJoltVector(primitive.Center);
                    centered.Get()->SetUserData(child.Id);
                    static_cast<JPH::ConvexShape*>(centered.Get().GetPtr())->SetMaterial(new JoltColliderMaterial(layer, child.Layer, child.Material));
                    settings.AddShape(position, rotation, centered.Get().GetPtr());
                }
                return centered;
            }, child.Shape);
            if (result.HasError()) return result;
        }
        return settings.Create();
    }
}
