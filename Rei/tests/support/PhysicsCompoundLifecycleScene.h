#pragma once

#include "NativeEngineFixture.h"

namespace rei::tests::compound_lifecycle
{
    inline constexpr i32 FIRST = 30, SECOND = 31, SOLID = 32, KINEMATIC_SOLID = 33, SENSOR = 34, JOINT = 35;
    inline constexpr i32 BOX = 7312, BODY = 7313, FIRST_TARGET = 36, SECOND_TARGET = 37;

    inline void PrepareScene(TemporaryDirectory& files)
    {
        const auto transform = [&](const math::Vector3& position, const i32 parent = 0)
        {
            const auto vector = [](const math::Vector3& p)
            {
                return nlohmann::json{{"x", {{"Value", p.x}}}, {"y", {{"Value", p.y}}}, {"z", {{"Value", p.z}}}};
            };
            auto data = SerializedField("_position", vector(position));
            data.update(SerializedField("_scale", vector({1, 1, 1})));
            if (parent != 0) data.update(SerializedField("_parent", parent));
            return SceneBehaviour(PROBE_TRANSFORM, data);
        };
        auto dynamic = SerializedField("_mass", 2.0f);
        auto kinematic = SerializedField("_kinematic", true);
        const auto object = [](const i32 id, const std::string& name, nlohmann::json::initializer_list_t behaviours)
        {
            return SceneObject(id, name, nlohmann::json::array(behaviours));
        };
        PrepareEngineResources(files, "compound-lifecycle", nlohmann::json::array({
            object(FIRST, "Carrier", {transform({0, 6, 0}), SceneBehaviour(BODY, dynamic)}),
            object(SECOND, "Kinematic carrier", {transform({12, 6, 0}), SceneBehaviour(BODY, kinematic)}),
            object(SOLID, "Solid", {transform({-2, 0, 0}, FIRST), SceneBehaviour(BOX)}),
            object(KINEMATIC_SOLID, "Kinematic solid", {transform({-2, 0, 0}, SECOND), SceneBehaviour(BOX)}),
            object(JOINT, "Intermediate transform", {transform({0, 0, 0}, SECOND)}),
            object(SENSOR, "Sensor", {transform({2, 0, 0}, FIRST), SceneBehaviour(BOX, SerializedField("_isTrigger", true))}),
            object(FIRST_TARGET, "First target", {transform({2, 10, 0}), SceneBehaviour(BOX)}),
            object(SECOND_TARGET, "Second target", {transform({18, 6, -4}), SceneBehaviour(BOX)})
        }));
    }
}
