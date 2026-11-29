#include "pch.h"
#include "catch_amalgamated.hpp"

#include <algorithm>

#include "Modules/Physics/PhysicsSimulation.h"

using namespace rei;
using namespace rei::physics;
using rei::physics::internal::PhysicsSimulation;

TEST_CASE("CCD stops fast bodies at thin solid walls and can be switched during simulation", "[native][physics-service][physics-ccd]")
{
    constexpr auto step = 1.0f / 60.0f;
    PhysicsSimulation physics({.Gravity = {}});
    const auto wall = physics.AddBox({}, {0.025f, 2, 2}, BodyMotion::Static);
    const BoxShape box{{0.1f, 0.1f, 0.1f}};
    const BodyTransform start{.Position = {-1, 0, 0}};
    const auto body = physics.AddBody(start, box, BodyMotion::Dynamic);
    REQUIRE(wall != BodyHandle{});
    REQUIRE(body != BodyHandle{});

    const auto shoot = [&]
    {
        REQUIRE(physics.SetBodyTransform(body, start));
        REQUIRE(physics.SetBodyVelocity(body, {.Linear = {120, 0, 0}}));
        REQUIRE(physics.Step(step));
        const auto pose = physics.GetBodyTransform(body);
        REQUIRE(pose);
        return pose->Position.x;
    };

    CHECK(shoot() > 0.8f);
    CHECK(physics.DrainColliderEvents().empty());
    REQUIRE(physics.SetBodyMotionProperties(body, {.ContinuousCollisionDetection = true}));
    CHECK(shoot() < 0.0f);
    const auto contacts = physics.DrainColliderEvents();
    CHECK(std::ranges::any_of(contacts, [&](const ColliderEvent& event)
    {
        return event.Entered && event.Kind == ColliderEventKind::Collision && event.First == wall && event.Second == body;
    }));

    REQUIRE(physics.SetBodyShape(body, CompoundShape{}));
    CHECK(shoot() > 0.8f);
    REQUIRE(physics.SetBodyShape(body, box));
    CHECK(shoot() < 0.0f);
    REQUIRE(physics.SetBodyMotionProperties(body, {}));
    CHECK(shoot() > 0.8f);
}

TEST_CASE("CCD follows collision layers on individual compound shapes", "[native][physics-service][physics-ccd]")
{
    PhysicsSimulation physics({.Gravity = {}});
    REQUIRE(physics.ConfigureCollisionLayers(R"({"layers":[],"disabled":[[0,4]]})"));
    constexpr glm::quat rotation{1, 0, 0, 0};
    const BoxShape wall{{0.025f, 2, 2}};
    const CompoundShape walls{{
        {wall, {0, 0, 0}, rotation, 1, 4},
        {wall, {1, 0, 0}, rotation, 2, 0}
    }};
    const auto target = physics.AddBody({}, walls, BodyMotion::Static);
    REQUIRE(target != BodyHandle{});
    const auto body = physics.AddBox({.Position = {-1, 0, 0}}, {0.1f, 0.1f, 0.1f}, BodyMotion::Dynamic);
    REQUIRE(body != BodyHandle{});
    REQUIRE(physics.SetBodyMotionProperties(body, {.ContinuousCollisionDetection = true}));
    REQUIRE(physics.SetBodyVelocity(body, {.Linear = {180, 0, 0}}));
    REQUIRE(physics.Step(1.0f / 60.0f));
    const auto pose = physics.GetBodyTransform(body);
    REQUIRE(pose);
    CHECK(pose->Position.x > 0.5f);
    CHECK(pose->Position.x < 1.0f);
    const auto contacts = physics.DrainColliderEvents();
    REQUIRE(contacts.size() == 1);
    CHECK(contacts[0].Entered);
    CHECK(contacts[0].First == target);
    CHECK(contacts[0].FirstShape == 2);
    CHECK(contacts[0].Second == body);
}
