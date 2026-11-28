#include "pch.h"
#include "BodyShapeValidation.h"

#include <algorithm>
#include <type_traits>
#include <unordered_set>

#include "Modules/Physics/PhysicsValidation.h"

namespace rei::physics
{
    namespace
    {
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

        bool IsValidCompound(const CompoundShape& shape, const u32 layerCount)
        {
            std::unordered_set<u64> ids;
            return std::ranges::all_of(shape.Children, [&](const CompoundChild& child)
            {
                return child.Id != 0 && ids.insert(child.Id).second &&
                    IsValidBodyTransform({child.Position, child.Rotation}) &&
                    (!child.Layer || *child.Layer < layerCount) &&
                    (!child.Material || IsValidPhysicsMaterial(*child.Material)) &&
                    std::visit([](const auto& primitive) { return IsValidShape(primitive); }, child.Shape);
            });
        }
    }

    bool IsValidBodyShape(const BodyShape& shape, const u32 layerCount)
    {
        return std::visit([layerCount](const auto& geometry)
        {
            if constexpr (std::is_same_v<std::decay_t<decltype(geometry)>, CompoundShape>)
                return IsValidCompound(geometry, layerCount);
            else
                return IsValidShape(geometry);
        }, shape);
    }
}
