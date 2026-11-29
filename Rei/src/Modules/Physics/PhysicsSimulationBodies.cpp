#include "pch.h"
#include "PhysicsSimulation.h"
#include "PhysicsValidation.h"

#include "Backend/IPhysicsBackend.h"
#include "Bodies/BodyShapeValidation.h"
#include "Bodies/StaticBoxSettings.h"

namespace rei::physics::internal
{
    namespace
    {
        bool IsValidMass(const f32 mass)
        {
            return std::isnormal(mass) && mass > 0.0f;
        }
    }

    BodyHandle PhysicsSimulation::AddStaticBox(const StaticBoxSettings& settings)
    {
        return AddBox(settings.Transform, settings.HalfExtents, BodyMotion::Static, settings.Layer);
    }

    BodyHandle PhysicsSimulation::AddBox(const BodyTransform& transform, const math::Vector3& halfExtents, const BodyMotion motion, const u8 layer)
    {
        return AddBox(transform, halfExtents, {0.0f, 0.0f, 0.0f}, motion, layer);
    }

    BodyHandle PhysicsSimulation::AddBox(const BodyTransform& transform, const math::Vector3& halfExtents,
        const math::Vector3& center, const BodyMotion motion, const u8 layer)
    {
        return AddBox(transform, halfExtents, center, motion, PhysicsMaterialProperties{}, layer);
    }

    BodyHandle PhysicsSimulation::AddBox(const BodyTransform& transform, const math::Vector3& halfExtents,
        const math::Vector3& center, const BodyMotion motion, const PhysicsMaterialProperties& material, const u8 layer)
    {
        return AddBox(transform, halfExtents, center, motion, material, layer, std::nullopt);
    }

    BodyHandle PhysicsSimulation::AddBox(const BodyTransform& transform, const math::Vector3& halfExtents,
        const math::Vector3& center, const BodyMotion motion, const PhysicsMaterialProperties& material, const u8 layer,
        std::optional<f32> mass, const bool isTrigger)
    {
        return AddBody(transform, BoxShape{halfExtents, center}, motion, material, layer, mass, isTrigger);
    }

    BodyHandle PhysicsSimulation::AddBody(const BodyTransform& transform, const BodyShape& shape, const BodyMotion motion,
        const PhysicsMaterialProperties& material, const u8 layer, std::optional<f32> mass, const bool isTrigger)
    {
        if (_nextBodyId == 0 || !IsValidBodyTransform(transform) || !IsValidBodyShape(shape, _settings.ObjectLayerCount)) return {};
        if (motion != BodyMotion::Static && motion != BodyMotion::Dynamic && motion != BodyMotion::Kinematic) return {};
        if (!IsValidPhysicsMaterial(material)) return {};
        if (motion != BodyMotion::Dynamic) mass.reset();
        if (mass && !IsValidMass(*mass)) return {};

        const BodyHandle body{_nextBodyId};
        if (_backend->AddBody(body, transform, shape, motion, layer, material, mass, isTrigger) != internal::BodyOperationStatus::Success)
            return {};

        ++_nextBodyId;
        return body;
    }

    std::optional<BodyTransform> PhysicsSimulation::GetBodyTransform(const BodyHandle body) const
    {
        return _backend->GetBodyTransform(body);
    }

    bool PhysicsSimulation::SetBodyTrigger(const BodyHandle body, const bool isTrigger)
    {
        return _backend->SetBodyTrigger(body, isTrigger) == internal::BodyOperationStatus::Success;
    }

    bool PhysicsSimulation::SetTriggerAttachment(const BodyHandle trigger, const BodyHandle parent, const BodyTransform& localPose)
    {
        if (!IsValidBodyTransform(localPose)) return false;
        return _backend->SetTriggerAttachment(trigger, parent, localPose) == internal::BodyOperationStatus::Success;
    }

    bool PhysicsSimulation::SetBodyLayer(const BodyHandle body, const u8 layer)
    {
        return _backend->SetBodyLayer(body, layer) == internal::BodyOperationStatus::Success;
    }

    bool PhysicsSimulation::SetBodyTransform(const BodyHandle body, const BodyTransform& transform)
    {
        if (!IsValidBodyTransform(transform)) return false;
        if (_backend->SetBodyTransform(body, transform) != internal::BodyOperationStatus::Success) return false;

        _syncContext.ResetInterpolatedPose(body, transform);
        return true;
    }

    bool PhysicsSimulation::SetKinematicTarget(const BodyHandle body, const BodyTransform& transform)
    {
        if (!IsValidBodyTransform(transform)) return false;
        return _backend->SetKinematicTarget(body, transform) == internal::BodyOperationStatus::Success;
    }

    bool PhysicsSimulation::SetBodyMaterial(const BodyHandle body, const PhysicsMaterialProperties& material)
    {
        if (!IsValidPhysicsMaterial(material)) return false;
        return _backend->SetBodyMaterial(body, material) == internal::BodyOperationStatus::Success;
    }

    bool PhysicsSimulation::SetBodyMass(const BodyHandle body, const f32 mass)
    {
        if (!IsValidMass(mass)) return false;
        return _backend->SetBodyMass(body, mass) == internal::BodyOperationStatus::Success;
    }

    bool PhysicsSimulation::SetBodyMotionProperties(const BodyHandle body, const BodyMotionProperties& properties)
    {
        return properties.IsValid() && _backend->SetBodyMotionProperties(body, properties) == internal::BodyOperationStatus::Success;
    }

    bool PhysicsSimulation::SetBoxHalfExtents(const BodyHandle body, const math::Vector3& halfExtents)
    {
        if (!IsValidHalfExtents(halfExtents)) return false;
        return _backend->SetBoxShape(body, halfExtents, std::nullopt) == internal::BodyOperationStatus::Success;
    }

    bool PhysicsSimulation::SetBoxShape(const BodyHandle body, const math::Vector3& halfExtents, const math::Vector3& center)
    {
        return SetBodyShape(body, BoxShape{halfExtents, center});
    }

    bool PhysicsSimulation::SetBodyShape(const BodyHandle body, const BodyShape& shape)
    {
        if (!IsValidBodyShape(shape, _settings.ObjectLayerCount)) return false;
        return _backend->SetBodyShape(body, shape) == internal::BodyOperationStatus::Success;
    }

    bool PhysicsSimulation::RemoveBody(const BodyHandle body)
    {
        return RemoveBody(body, false);
    }

    bool PhysicsSimulation::RemoveBody(const BodyHandle body, const bool triggerBecomesSolid)
    {
        if (_backend->RemoveBody(body, triggerBecomesSolid) != internal::BodyOperationStatus::Success) return false;
        _syncContext.RetireCollider(body);
        return true;
    }
}
