#pragma once

#include "NativeEngineFixture.h"

namespace rei::tests
{
    inline constexpr i32 BOX_COLLIDER_ID = 7312;
    inline constexpr i32 SPHERE_COLLIDER_ID = 7314;
    inline constexpr i32 CAPSULE_COLLIDER_ID = 7315;
    inline constexpr i32 PHYSICS_BODY_ID = 7313;

    inline nlohmann::json VectorFields(const f32 x, const f32 y, const f32 z)
    {
        return {{"x", {{"Value", x}}}, {"y", {{"Value", y}}}, {"z", {{"Value", z}}}};
    }

    inline void PrepareBoxScene(TemporaryDirectory& files)
    {
        auto parent = SerializedField("_position", VectorFields(4, 0, 0));
        parent.update(SerializedField("_scale", VectorFields(2, 1, 1)));
        auto child = SerializedField("_parent", 7);
        child.update(SerializedField("_position", VectorFields(1, 0, 0)));
        child.update(SerializedField("_scale", VectorFields(1, 1, 1)));
        PrepareEngineResources(files, "box-collider", nlohmann::json::array({
            SceneObject(7, "Parent", nlohmann::json::array({SceneBehaviour(PROBE_TRANSFORM, parent)})),
            SceneObject(8, "Box", nlohmann::json::array({
                SceneBehaviour(PROBE_TRANSFORM, child),
                SceneBehaviour(BOX_COLLIDER_ID, SerializedField("_size", VectorFields(2, 2, 2)))
            }))
        }));
    }
}
