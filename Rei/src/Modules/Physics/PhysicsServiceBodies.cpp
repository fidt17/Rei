#include "pch.h"
#include "PhysicsService.h"
#include "PhysicsValidation.h"

#include <algorithm>
#include <unordered_set>

#include "Backend/IPhysicsBackend.h"
#include "Bodies/StaticBoxSettings.h"

namespace rei::physics
{
    namespace
    {
        bool IsValidTransform(const BodyTransform& transform)
        {
            return IsFinite(transform.Position) && IsUnitRotation(transform.Rotation);
        }

        bool IsValidShape(const BoxShape& shape)
        {
            return IsValidHalfExtents(shape.HalfExtents) && IsFinite(shape.Center);
        }

        bool IsValidShape(const SphereShape& shape)
        {
            return std::isfinite(shape.Radius) && shape.Radius > 0 && IsFinite(shape.Center);
        }

        bool IsValidShape(const CapsuleShape& shape)
        {
            return std::isfinite(shape.Radius) && shape.Radius > 0 &&
                std::isfinite(shape.CylinderHalfHeight) && shape.CylinderHalfHeight >= 0 &&
                std::isfinite(shape.Radius + shape.CylinderHalfHeight) && IsFinite(shape.Center);
        }

        bool IsValidMaterial(const PhysicsMaterialProperties& material)
        {
            return std::isfinite(material.Friction) && material.Friction >= 0.0f &&
                material.Bounciness >= 0.0f && material.Bounciness <= 1.0f;
        }

        bool IsValidShape(const CompoundShape& shape)
        {
            std::unordered_set<u64> ids;
            return std::ranges::all_of(shape.Children, [&](const CompoundChild& child)
            {
                return child.Id != 0 && ids.insert(child.Id).second && IsValidTransform({child.Position, child.Rotation}) &&
                    (!child.Material || IsValidMaterial(*child.Material)) &&
                    std::visit([](const auto& primitive) { return IsValidShape(primitive); }, child.Shape);
            });
        }

        bool IsValidShape(const BodyShape& shape)
        {
            return std::visit([](const auto& geometry) { return IsValidShape(geometry); }, shape);
        }

        bool AreValidShapeLayers(const BodyShape& shape, const u32 layerCount)
        {
            const auto* compound = std::get_if<CompoundShape>(&shape);
            return !compound || std::ranges::all_of(compound->Children, [layerCount](const CompoundChild& child)
            {
                return !child.Layer || *child.Layer < layerCount;
            });
        }

        bool IsValidMass(const f32 mass)
        {
            return std::isnormal(mass) && mass > 0.0f;
        }
    }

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
        if (_nextBodyId == 0 || !IsValidTransform(transform) || !IsValidShape(shape) || !AreValidShapeLayers(shape, _settings.ObjectLayerCount)) return {};
        if (motion != BodyMotion::Static && motion != BodyMotion::Dynamic && motion != BodyMotion::Kinematic) return {};
        if (!IsValidMaterial(material)) return {};
        if (motion != BodyMotion::Dynamic) mass.reset();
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

    bool PhysicsService::SetBodyTrigger(const BodyHandle body, const bool isTrigger)
    {
        return _backend->SetBodyTrigger(body, isTrigger) == internal::BodyOperationStatus::Success;
    }

    bool PhysicsService::SetTriggerAttachment(const BodyHandle trigger, const BodyHandle parent, const BodyTransform& localPose)
    {
        if (!IsValidTransform(localPose)) return false;
        return _backend->SetTriggerAttachment(trigger, parent, localPose) == internal::BodyOperationStatus::Success;
    }

    bool PhysicsService::SetBodyLayer(const BodyHandle body, const u8 layer)
    {
        return _backend->SetBodyLayer(body, layer) == internal::BodyOperationStatus::Success;
    }

    bool PhysicsService::SetBodyTransform(const BodyHandle body, const BodyTransform& transform)
    {
        if (!IsValidTransform(transform)) return false;
        if (_backend->SetBodyTransform(body, transform) != internal::BodyOperationStatus::Success) return false;

        auto& interpolation = _syncContext.GetPoseInterpolation();
        if (!interpolation.Empty())
        {
            const auto owner = _syncContext.GetColliderOwner(body).Entity;
            if (interpolation.Tracks(owner, body)) interpolation.Track(owner, body, transform);
        }
        return true;
    }

    bool PhysicsService::SetKinematicTarget(const BodyHandle body, const BodyTransform& transform)
    {
        if (!IsValidTransform(transform)) return false;
        return _backend->SetKinematicTarget(body, transform) == internal::BodyOperationStatus::Success;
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

    bool PhysicsService::SetBodyMotionProperties(const BodyHandle body, const BodyMotionProperties& properties)
    {
        return properties.IsValid() && _backend->SetBodyMotionProperties(body, properties) == internal::BodyOperationStatus::Success;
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
        if (!IsValidShape(shape) || !AreValidShapeLayers(shape, _settings.ObjectLayerCount)) return false;
        return _backend->SetBodyShape(body, shape) == internal::BodyOperationStatus::Success;
    }

    bool PhysicsService::RemoveBody(const BodyHandle body)
    {
        return RemoveBody(body, false);
    }

    bool PhysicsService::RemoveBody(const BodyHandle body, const bool triggerBecomesSolid)
    {
        if (_backend->RemoveBody(body, triggerBecomesSolid) != internal::BodyOperationStatus::Success) return false;
        _syncContext.RetireCollider(body);
        return true;
    }
}
