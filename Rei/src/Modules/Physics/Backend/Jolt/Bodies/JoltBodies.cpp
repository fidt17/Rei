#include "pch.h"
#include "../JoltPhysicsBackendImpl.h"

#include "../JoltConversions.h"

#include <Jolt/Physics/Body/BodyCreationSettings.h>
#include <Jolt/Physics/Body/BodyLock.h>

namespace rei::physics::internal
{
    BodyOperationStatus JoltPhysicsBackend::AddBody(const BodyHandle body, const BodyTransform& transform, const BodyShape& geometry,
        const BodyMotion motion, const u8 layer, const PhysicsMaterialProperties& material,
        const std::optional<f32> mass, const bool isTrigger)
    {
        if (body.BodyId == 0) return BodyOperationStatus::InvalidHandle;
        if (layer >= _objectLayerCount) return BodyOperationStatus::InvalidLayer;
        const auto [entry, inserted] = _bodies.try_emplace(body.BodyId);
        if (!inserted) return BodyOperationStatus::InvalidHandle;

        const auto compoundLayer = std::holds_alternative<CompoundShape>(geometry) ? std::make_shared<u8>(layer) : nullptr;
        const auto shape = CreateShape(geometry, compoundLayer);
        if (shape.HasError())
        {
            _bodies.erase(entry);
            return BodyOperationStatus::BackendFailure;
        }

        const bool dynamic = motion == BodyMotion::Dynamic;
        const auto nativeMotion = dynamic ? JPH::EMotionType::Dynamic
            : motion == BodyMotion::Kinematic ? JPH::EMotionType::Kinematic : JPH::EMotionType::Static;
        JPH::BodyCreationSettings settings(shape.Get().GetPtr(), ToJoltPosition(transform.Position),
            ToJoltRotation(transform.Rotation), nativeMotion, compoundLayer ? static_cast<JPH::ObjectLayer>(_objectLayerCount) : layer);
        settings.mUserData = body.BodyId;
        settings.mIsSensor = isTrigger;
        // Keep separate contacts when two child shapes touch the same body.
        settings.mUseManifoldReduction = !std::holds_alternative<CompoundShape>(geometry);
        settings.mFriction = material.Friction;
        settings.mRestitution = material.Bounciness;
        constexpr BodyMotionProperties defaults;
        settings.mGravityFactor = defaults.GravityFactor;
        settings.mLinearDamping = defaults.LinearDamping;
        settings.mAngularDamping = defaults.AngularDamping;
        if (dynamic && mass)
        {
            settings.mOverrideMassProperties = JPH::EOverrideMassProperties::CalculateInertia;
            settings.mMassPropertiesOverride.mMass = *mass;
        }
        const auto activation = dynamic ? JPH::EActivation::Activate : JPH::EActivation::DontActivate;
        const auto id = _world.GetBodyInterface().CreateAndAddBody(settings, activation);
        if (id.IsInvalid())
        {
            _bodies.erase(entry);
            return BodyOperationStatus::CapacityExceeded;
        }
        entry->second = {id, dynamic ? mass : std::nullopt, compoundLayer};
        if (isTrigger) _triggers.try_emplace(body.BodyId, Trigger{id, {}, {}});
        return BodyOperationStatus::Success;
    }

    std::optional<BodyTransform> JoltPhysicsBackend::GetBodyTransform(const BodyHandle body) const
    {
        const auto entry = _bodies.find(body.BodyId);
        if (entry == _bodies.end()) return std::nullopt;

        JPH::RVec3 position;
        JPH::Quat rotation;
        _world.GetBodyInterface().GetPositionAndRotation(entry->second.Id, position, rotation);
        return BodyTransform{FromJoltPosition(position), FromJoltRotation(rotation)};
    }

    BodyOperationStatus JoltPhysicsBackend::SetBodyTrigger(const BodyHandle body, const bool isTrigger)
    {
        const auto entry = _bodies.find(body.BodyId);
        if (entry == _bodies.end()) return BodyOperationStatus::InvalidHandle;

        auto& bodies = _world.GetBodyInterface();
        const auto id = entry->second.Id;
        if (_triggers.contains(body.BodyId) == isTrigger) return BodyOperationStatus::Success;
        if (isTrigger) RemovePairs(_collisionPairs, body, ColliderEventKind::Collision, true);
        else RemovePairs(_triggerPairs, body, ColliderEventKind::Trigger, true);
        bodies.SetIsSensor(id, isTrigger);
        bodies.InvalidateContactCache(id);
        if (isTrigger) _triggers.try_emplace(body.BodyId, Trigger{id, {}, {}});
        else _triggers.erase(body.BodyId);
        return BodyOperationStatus::Success;
    }

    BodyOperationStatus JoltPhysicsBackend::SetBodyLayer(const BodyHandle body, const u8 layer)
    {
        const auto entry = _bodies.find(body.BodyId);
        if (entry == _bodies.end()) return BodyOperationStatus::InvalidHandle;
        if (layer >= _objectLayerCount) return BodyOperationStatus::InvalidLayer;

        auto& bodies = _world.GetBodyInterface();
        const auto id = entry->second.Id;
        if (entry->second.CompoundLayer) *entry->second.CompoundLayer = layer;
        else bodies.SetObjectLayer(id, layer);
        _movedBodies.insert(body.BodyId);
        bodies.InvalidateContactCache(id);
        return BodyOperationStatus::Success;
    }

    void JoltPhysicsBackend::DisableLayerPair(const u8 first, const u8 second)
    {
        if (first < _objectLayerCount && second < _objectLayerCount) _layerPairs.DisableCollision(first, second);
    }

    BodyOperationStatus JoltPhysicsBackend::SetBodyTransform(const BodyHandle body, const BodyTransform& transform)
    {
        const auto entry = _bodies.find(body.BodyId);
        if (entry == _bodies.end()) return BodyOperationStatus::InvalidHandle;

        auto& bodies = _world.GetBodyInterface();
        const auto id = entry->second.Id;
        if (_kinematicTargets.erase(body.BodyId) != 0)
            bodies.SetLinearAndAngularVelocity(id, JPH::Vec3::sZero(), JPH::Vec3::sZero());
        bodies.SetPositionAndRotation(id, ToJoltPosition(transform.Position),
            ToJoltRotation(transform.Rotation), JPH::EActivation::Activate);
        _movedBodies.insert(body.BodyId);
        return BodyOperationStatus::Success;
    }

    BodyOperationStatus JoltPhysicsBackend::SetBodyMaterial(const BodyHandle body, const PhysicsMaterialProperties& material)
    {
        const auto entry = _bodies.find(body.BodyId);
        if (entry == _bodies.end()) return BodyOperationStatus::InvalidHandle;

        const JPH::BodyLockWrite lock(_world.GetBodyLockInterface(), entry->second.Id);
        if (!lock.Succeeded()) return BodyOperationStatus::BackendFailure;

        auto& nativeBody = lock.GetBody();
        nativeBody.SetFriction(material.Friction);
        nativeBody.SetRestitution(material.Bounciness);
        return BodyOperationStatus::Success;
    }

    BodyOperationStatus JoltPhysicsBackend::SetBodyMotionProperties(const BodyHandle body, const BodyMotionProperties& properties)
    {
        const auto entry = _bodies.find(body.BodyId);
        if (entry == _bodies.end()) return BodyOperationStatus::InvalidHandle;

        const auto id = entry->second.Id;
        bool gravityChanged = false;
        bool axesChanged = false;
        {
            const JPH::BodyLockWrite lock(_world.GetBodyLockInterface(), id);
            if (!lock.Succeeded() || !lock.GetBody().IsDynamic()) return BodyOperationStatus::BackendFailure;

            auto& motion = *lock.GetBody().GetMotionProperties();
            gravityChanged = motion.GetGravityFactor() != properties.GravityFactor;
            motion.SetGravityFactor(properties.GravityFactor);
            motion.SetLinearDamping(properties.LinearDamping);
            motion.SetAngularDamping(properties.AngularDamping);
            axesChanged = ApplyAxisLocks(lock.GetBody(), entry->second, properties);
        }
        auto& bodies = _world.GetBodyInterface();
        if (entry->second.ContinuousCollisionDetection != properties.ContinuousCollisionDetection)
        {
            entry->second.ContinuousCollisionDetection = properties.ContinuousCollisionDetection;
            ApplyMotionQuality(entry->second, *bodies.GetShape(id));
        }
        if (gravityChanged || axesChanged) bodies.ActivateBody(id);
        return BodyOperationStatus::Success;
    }

    void JoltPhysicsBackend::ApplyMotionQuality(const Body& body, const JPH::Shape& shape)
    {
        // Linear casts need a solid shape with a positive inner radius.
        const auto quality = body.ContinuousCollisionDetection && shape.GetInnerRadius() > 0.0f
            ? JPH::EMotionQuality::LinearCast : JPH::EMotionQuality::Discrete;
        _world.GetBodyInterface().SetMotionQuality(body.Id, quality);
    }

    BodyOperationStatus JoltPhysicsBackend::RemoveBody(const BodyHandle body, const bool triggerBecomesSolid)
    {
        const auto entry = _bodies.find(body.BodyId);
        if (entry == _bodies.end()) return BodyOperationStatus::InvalidHandle;

        auto& bodies = _world.GetBodyInterface();
        RemoveScheduledLoads(entry->second.Id);
        _triggers.erase(body.BodyId);
        _movedBodies.erase(body.BodyId);
        _kinematicTargets.erase(body.BodyId);
        RemovePairs(_triggerPairs, body, ColliderEventKind::Trigger, triggerBecomesSolid);
        RemovePairs(_collisionPairs, body, ColliderEventKind::Collision, true);
        bodies.RemoveBody(entry->second.Id);
        bodies.DestroyBody(entry->second.Id);
        _bodies.erase(entry);
        return BodyOperationStatus::Success;
    }
}
