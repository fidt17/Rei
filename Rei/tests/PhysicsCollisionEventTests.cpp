#include "pch.h"
#include "Modules/Physics/PhysicsSimulation.h"
#include "catch_amalgamated.hpp"

using namespace rei;
using namespace rei::physics;
using rei::physics::internal::PhysicsSimulation;

TEST_CASE("Trigger overlaps survive sleep and produce one transition per pair", "[native][physics-service][physics-trigger]")
{
    PhysicsSimulation physics;
    constexpr f32 step = 1.0f / 60.0f;
    const auto floor = physics.AddBox({.Position = {0, -0.5f, 0}}, {8, 0.5f, 3}, BodyMotion::Static);
    const auto zone = physics.AddBox({.Position = {0, 1, 0}}, {1, 1, 1}, {}, BodyMotion::Static, {}, 0, std::nullopt, true);
    const auto body = physics.AddBox({.Position = {-3, 0.55f, 0}}, {0.5f, 0.5f, 0.5f}, {}, BodyMotion::Dynamic, {.Friction = 0}, 0, 1.0f);
    REQUIRE(floor != BodyHandle{});
    REQUIRE(zone != BodyHandle{});
    REQUIRE(body != BodyHandle{});

    const auto drainTriggers = [&]
    {
        auto events = physics.DrainColliderEvents();
        std::erase_if(events, [](const ColliderEvent& event) { return event.Kind != ColliderEventKind::Trigger; });
        return events;
    };
    const auto checkEvent = [&](const bool entered)
    {
        const auto events = drainTriggers();
        REQUIRE(events.size() == 1);
        CHECK(events[0].First == zone);
        CHECK(events[0].Second == body);
        CHECK(events[0].Entered == entered);
    };
    REQUIRE(physics.SetBodyVelocity(body, {.Linear = {5, 0, 0}}));
    for (i32 i = 0; i < 100; ++i) REQUIRE(physics.Step(step));
    const auto moved = physics.GetBodyTransform(body);
    REQUIRE(moved.has_value());
    CHECK(moved->Position.x > 2.0f);
    const auto passed = drainTriggers();
    REQUIRE(passed.size() == 2);
    CHECK(passed[0].Entered);
    CHECK_FALSE(passed[1].Entered);
    CHECK(passed[0].First == zone);
    CHECK(passed[0].Second == body);

    REQUIRE(physics.ResetBodyMotion(body));
    REQUIRE(physics.SetBodyTransform(body, {.Position = {0, 0.55f, 0}}));
    REQUIRE(physics.Step(step));
    checkEvent(true);
    for (i32 i = 0; i < 150; ++i) REQUIRE(physics.Step(step));
    CHECK(drainTriggers().empty());

    REQUIRE(physics.SetBodyTrigger(zone, false));
    REQUIRE(physics.Step(step));
    checkEvent(false);
    REQUIRE(physics.SetBodyTrigger(zone, true));
    REQUIRE(physics.Step(step));
    checkEvent(true);
    REQUIRE(physics.RemoveBody(body));
    checkEvent(false);
    REQUIRE(physics.Step(step));
    CHECK(drainTriggers().empty());
}

TEST_CASE("Collision layers filter solid contacts and trigger overlaps", "[native][physics-service][physics-layers]")
{
    PhysicsSimulation physics;
    CHECK_FALSE(physics.ConfigureCollisionLayers(R"({"layers":[],"disabled":[[0,42]]})"));
    REQUIRE(physics.ConfigureCollisionLayers(R"({"layers":[{"id":8,"name":"Wall"},{"id":9,"name":"Volume"},{"id":10,"name":"Pass"}],"disabled":[[8,10],[10,9]]})"));
    CHECK(physics.ResolveCollisionLayer(10) == 10);
    CHECK(physics.ResolveCollisionLayer(255) == 0);
    CHECK(physics.ResolveCollisionLayer(-1) == 0);

    const PhysicsMaterialProperties slick{.Friction = 0};
    const auto floor = physics.AddBody({.Position = {0, -0.5f, 0}}, BoxShape{{8, 0.5f, 20}, {}}, BodyMotion::Static, slick);
    const auto wall = physics.AddBody({.Position = {0, 1, 2}}, BoxShape{{8, 1, 0.2f}, {}}, BodyMotion::Static, slick, 8);
    const auto trigger = physics.AddBody({.Position = {0, 1, 0}}, BoxShape{{8, 1, 0.5f}, {}}, BodyMotion::Static, slick, 9, {}, true);
    const auto blocked = physics.AddBody({.Position = {-3, 0.51f, -2.5f}}, BoxShape{{0.5f, 0.5f, 0.5f}, {}}, BodyMotion::Dynamic, slick, 0, 1.0f);
    const auto passing = physics.AddBody({.Position = {3, 0.51f, -2.5f}}, BoxShape{{0.5f, 0.5f, 0.5f}, {}}, BodyMotion::Dynamic, slick, 10, 1.0f);
    for (const auto handle : {floor, wall, trigger, blocked, passing}) REQUIRE(handle != BodyHandle{});
    REQUIRE(physics.SetBodyVelocity(blocked, {.Linear = {0, 0, 5}}));
    REQUIRE(physics.SetBodyVelocity(passing, {.Linear = {0, 0, 5}}));
    for (i32 i = 0; i < 75; ++i) REQUIRE(physics.Step(1.0f / 60.0f));
    CHECK(physics.GetBodyTransform(blocked)->Position.z == Catch::Approx(1.3f).margin(0.04f));
    CHECK(physics.GetBodyTransform(passing)->Position.z > 3.0f);

    const auto events = physics.DrainColliderEvents();
    const auto count = [&](BodyHandle obstacle, BodyHandle body, ColliderEventKind kind, bool entered)
    {
        return std::ranges::count_if(events, [&](const ColliderEvent& event)
        {
            return event.First == obstacle && event.Second == body && event.Kind == kind && event.Entered == entered;
        });
    };
    CHECK(count(wall, blocked, ColliderEventKind::Collision, true) == 1);
    CHECK(count(trigger, blocked, ColliderEventKind::Trigger, true) == 1);
    CHECK(count(trigger, blocked, ColliderEventKind::Trigger, false) == 1);
    CHECK(count(wall, passing, ColliderEventKind::Collision, true) == 0);
    CHECK(count(trigger, passing, ColliderEventKind::Trigger, true) == 0);

    REQUIRE(physics.SetBodyLayer(blocked, 10));
    REQUIRE(physics.SetBodyVelocity(blocked, {.Linear = {0, 0, 5}}));
    for (i32 i = 0; i < 30; ++i) REQUIRE(physics.Step(1.0f / 60.0f));
    CHECK(physics.GetBodyTransform(blocked)->Position.z > 3.0f);
}

TEST_CASE("Solid collision transitions survive resting and end on separation or removal", "[native][physics-service][physics-collision]")
{
    PhysicsSimulation physics;
    constexpr f32 step = 1.0f / 60.0f;
    const auto floor = physics.AddBox({.Position = {0, -0.5f, 0}}, {2, 0.5f, 2}, BodyMotion::Static);
    const auto sensor = physics.AddBody({.Position = {0, 1, 0}}, SphereShape{0.7f, {}}, BodyMotion::Static, {}, 0, std::nullopt, true);
    const auto body = physics.AddBody({.Position = {0, 3, 0}}, SphereShape{0.5f, {}}, BodyMotion::Dynamic, {}, 0, 1.0f);
    REQUIRE(floor != BodyHandle{});
    REQUIRE(sensor != BodyHandle{});
    REQUIRE(body != BodyHandle{});
    const auto expectCollision = [&](const bool entered, const bool expectTriggerEntry = false)
    {
        auto events = physics.DrainColliderEvents();
        if (expectTriggerEntry) CHECK(std::ranges::any_of(events, [&](const ColliderEvent& event)
        {
            return event.Kind == ColliderEventKind::Trigger && event.Entered && event.First == sensor && event.Second == body;
        }));
        std::erase_if(events, [](const ColliderEvent& event) { return event.Kind != ColliderEventKind::Collision; });
        REQUIRE(events.size() == 1);
        CHECK(events[0].First == floor);
        CHECK(events[0].Second == body);
        CHECK(events[0].Entered == entered);
    };
    const auto settle = [&]
    {
        for (i32 i = 0; i < 120; ++i) REQUIRE(physics.Step(step));
    };
    settle();
    expectCollision(true, true);
    settle();
    CHECK(physics.DrainColliderEvents().empty());
    const auto pose = physics.GetBodyTransform(body);
    REQUIRE(pose.has_value());
    CHECK(pose->Position.y == Catch::Approx(0.5f).margin(0.025f));

    REQUIRE(physics.SetBodyTransform(floor, {.Position = {8, -0.5f, 0}}));
    REQUIRE(physics.Step(step));
    expectCollision(false);
    REQUIRE(physics.SetBodyTransform(floor, {.Position = {0, -0.5f, 0}}));
    REQUIRE(physics.SetBodyTransform(body, {.Position = {0, 2, 0}}));
    settle();
    expectCollision(true);
    REQUIRE(physics.RemoveBody(floor));
    expectCollision(false);
    REQUIRE(physics.Step(step));
    CHECK(physics.DrainColliderEvents().empty());
}
