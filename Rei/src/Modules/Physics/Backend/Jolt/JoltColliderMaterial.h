#pragma once

#include <memory>
#include <optional>
#include <utility>

#include "Modules/Physics/Bodies/PhysicsMaterialProperties.h"

#ifdef REI_USE_JOLT_CONFIG_HEADER
#include "ReiJoltConfig.h"
#endif
#include <Jolt/Jolt.h>
#include <Jolt/Physics/Collision/PhysicsMaterial.h>
#include <Jolt/Physics/Collision/ObjectLayer.h>
#include <Jolt/Physics/Collision/Shape/Shape.h>
#include <Jolt/Physics/Collision/Shape/SubShapeID.h>

namespace rei::physics::internal
{
    class JoltColliderMaterial final : public JPH::PhysicsMaterial
    {
    public:
        JoltColliderMaterial(std::shared_ptr<const u8> parentLayer, std::optional<u8> layer,
            std::optional<PhysicsMaterialProperties> material)
            : _parentLayer(std::move(parentLayer)), _layer(layer), _material(material)
        {
        }

        u8 GetLayer() const { return _layer.value_or(*_parentLayer); }
        const std::optional<PhysicsMaterialProperties>& GetProperties() const { return _material; }

        static const JoltColliderMaterial* Find(const JPH::Shape& root, const JPH::SubShapeID& id)
        {
            if (root.GetSubShapeUserData(id) == 0) return nullptr;
            return static_cast<const JoltColliderMaterial*>(root.GetMaterial(id));
        }

        static JPH::ObjectLayer ResolveLayer(const JPH::Shape& root, const JPH::SubShapeID& id, const JPH::ObjectLayer bodyLayer)
        {
            const auto* material = Find(root, id);
            return material ? material->GetLayer() : bodyLayer;
        }

        static const JoltColliderMaterial* FindLeaf(const JPH::Shape& shape)
        {
            if (shape.GetType() != JPH::EShapeType::Convex || shape.GetUserData() == 0) return nullptr;
            return static_cast<const JoltColliderMaterial*>(shape.GetMaterial({}));
        }

    private:
        std::shared_ptr<const u8> _parentLayer;
        std::optional<u8> _layer;
        std::optional<PhysicsMaterialProperties> _material;
    };
}
