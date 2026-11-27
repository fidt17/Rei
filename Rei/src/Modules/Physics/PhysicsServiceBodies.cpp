#include "pch.h"
#include "PhysicsService.h"
#include "PhysicsValidation.h"

#include "Backend/IPhysicsBackend.h"
#include "Bodies/StaticBoxSettings.h"

namespace rei::physics
{
    namespace
    {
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
            if (const auto* sphere = std::get_if<SphereShape>(&shape))
                return std::isfinite(sphere->Radius) && sphere->Radius > 0 && IsFinite(sphere->Center);
            const auto& capsule = std::get<CapsuleShape>(shape);
            return std::isfinite(capsule.Radius) && capsule.Radius > 0 &&
                std::isfinite(capsule.CylinderHalfHeight) && capsule.CylinderHalfHeight >= 0 &&
                std::isfinite(capsule.Radius + capsule.CylinderHalfHeight) && IsFinite(capsule.Center);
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

    bool PhysicsService::SetBodyTrigger(const BodyHandle body, const bool isTrigger)
    {
        return _backend->SetBodyTrigger(body, isTrigger) == internal::BodyOperationStatus::Success;
    }

    bool PhysicsService::SetBodyLayer(const BodyHandle body, const u8 layer)
    {
        return _backend->SetBodyLayer(body, layer) == internal::BodyOperationStatus::Success;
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
}
