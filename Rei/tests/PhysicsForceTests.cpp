#include "pch.h"
#include "Modules/Physics/PhysicsSimulation.h"
#include "catch_amalgamated.hpp"
#include <cmath>
#include <limits>

using namespace rei;
using namespace rei::physics;
using rei::physics::internal::PhysicsSimulation;

TEST_CASE("A timed force accumulates and stops at its simulation-time limit", "[native][physics-service][physics-force]")
{
    PhysicsSimulation physics;
    constexpr f32 stepSeconds = 1.0f / 60.0f;
    const math::Vector3 halfExtents{0.5f, 0.5f, 0.5f};
    const auto body = physics.AddBox({}, halfExtents, {}, BodyMotion::Dynamic, {}, 0, 1.0f);
    const auto staticBody = physics.AddBox({.Position = {0, 0, 5}}, halfExtents, BodyMotion::Static);
    REQUIRE(body != BodyHandle{});
    REQUIRE(staticBody != BodyHandle{});
    const math::Vector3 force{60, 0, 0};
    CHECK_FALSE(physics.ApplyForce(staticBody, force, 0.025f));
    CHECK_FALSE(physics.ApplyForce({}, force, 0.025f));
    CHECK_FALSE(physics.ApplyForce(body, {}, 0.025f));
    CHECK_FALSE(physics.ApplyForce(body, force, 0.0f));
    CHECK_FALSE(physics.ApplyForce(body, force, -1.0f));
    CHECK_FALSE(physics.ApplyForce(body, force, std::numeric_limits<f32>::infinity()));
    REQUIRE(physics.ApplyForce(body, force, 0.025f));
    REQUIRE(physics.ApplyForce(body, force, 0.025f));

    const auto stepAndReadX = [&]
    {
        REQUIRE(physics.Step(stepSeconds));
        const auto pose = physics.GetBodyTransform(body);
        REQUIRE(pose.has_value());
        return pose->Position.x;
    };
    const auto first = stepAndReadX();
    const auto second = stepAndReadX();
    const auto third = stepAndReadX();
    CHECK(first == Catch::Approx(2.0f * stepSeconds).margin(0.001f));
    CHECK(second - first == Catch::Approx(3.0f * stepSeconds).margin(0.001f));
    CHECK(third - second == Catch::Approx(second - first).margin(0.001f));

    REQUIRE(physics.ApplyForce(body, force, 1.0f));
    REQUIRE(physics.ResetBodyMotion(body));
    CHECK(stepAndReadX() == Catch::Approx(third).margin(0.0001f));
    REQUIRE(physics.ApplyForce(body, force, 1.0f));
    REQUIRE(physics.RemoveBody(body));
    const auto replacement = physics.AddBox({}, halfExtents, {}, BodyMotion::Dynamic, {}, 0, 1.0f);
    REQUIRE(replacement != BodyHandle{});
    REQUIRE(physics.Step(stepSeconds));
    const auto pose = physics.GetBodyTransform(replacement);
    REQUIRE(pose.has_value());
    CHECK(pose->Position.x == 0.0f);
}

TEST_CASE("A sustained force follows its point on the body", "[native][physics-service][physics-force]")
{
    PhysicsSimulation physics;
    const math::Vector3 force{6, 0, 0};
    const math::Vector3 halfExtents{0.5f, 0.5f, 0.5f};
    const math::Vector3 centerStart{10, 7, -6};
    const math::Vector3 edgeStart{10, 7, 0};
    const math::Vector3 movedStart{10, 7, 6};
    const math::Vector3 edgeOffset{0, 0, 0.3f};
    const auto center = physics.AddBox({.Position = centerStart}, halfExtents, {}, BodyMotion::Dynamic, {}, 0, 1.0f);
    const auto edge = physics.AddBox({.Position = edgeStart}, halfExtents, {}, BodyMotion::Dynamic, {}, 0, 1.0f);
    const auto moved = physics.AddBox({.Position = movedStart}, halfExtents, {}, BodyMotion::Dynamic, {}, 0, 1.0f);
    REQUIRE(center != BodyHandle{});
    REQUIRE(edge != BodyHandle{});
    REQUIRE(moved != BodyHandle{});
    CHECK_FALSE(physics.ApplyForce(center, force, {0, std::numeric_limits<f32>::quiet_NaN(), 0}, 0.35f));
    REQUIRE(physics.ApplyForce(center, force, centerStart, 0.35f));
    REQUIRE(physics.ApplyForce(edge, force, edgeStart + edgeOffset, 0.35f));
    REQUIRE(physics.ApplyForce(moved, force, movedStart + edgeOffset, 0.35f));

    // Rotating the attached point onto the force axis removes its lever arm.
    const auto movedRotation = glm::angleAxis(glm::half_pi<f32>(), glm::vec3(0, 1, 0));
    REQUIRE(physics.SetBodyTransform(moved, {.Position = {10, 7, 9}, .Rotation = movedRotation}));
    for (i32 step = 0; step < 15; ++step) REQUIRE(physics.Step(1.0f / 60.0f));

    const auto centerPose = physics.GetBodyTransform(center);
    const auto edgePose = physics.GetBodyTransform(edge);
    const auto movedPose = physics.GetBodyTransform(moved);
    REQUIRE(centerPose.has_value());
    REQUIRE(edgePose.has_value());
    REQUIRE(movedPose.has_value());
    CHECK(centerPose->Position.x > 10.16f);
    CHECK(edgePose->Position.x == Catch::Approx(centerPose->Position.x).margin(0.002f));
    CHECK(movedPose->Position.x == Catch::Approx(centerPose->Position.x).margin(0.002f));
    CHECK(centerPose->Rotation.w == Catch::Approx(1.0f));
    CHECK(edgePose->Rotation.y > 0.10f);
    CHECK(std::abs(glm::dot(movedPose->Rotation, movedRotation)) == Catch::Approx(1.0f).margin(0.0001f));

    REQUIRE(physics.ResetBodyMotion(moved));
    const math::Vector3 shiftedStart{10, 7, 9};
    REQUIRE(physics.SetBodyTransform(moved, {.Position = shiftedStart}));
    REQUIRE(physics.ApplyForce(moved, force, shiftedStart, 0.35f));
    REQUIRE(physics.SetBoxShape(moved, halfExtents, {0, 0, 0.25f}));
    for (i32 step = 0; step < 15; ++step) REQUIRE(physics.Step(1.0f / 60.0f));
    const auto shifted = physics.GetBodyTransform(moved);
    REQUIRE(shifted.has_value());
    CHECK(shifted->Rotation.y < -0.08f);
}

TEST_CASE("Timed torque spins a body in place and stops accelerating when it expires", "[native][physics-service][physics-torque]")
{
    PhysicsSimulation physics;
    constexpr f32 stepSeconds = 0.02f;
    const math::Vector3 start{2, 5, 3};
    const math::Vector3 halfExtents{0.5f, 0.5f, 0.5f};
    const math::Vector3 torque{0, 5, 0};
    const auto body = physics.AddBox({.Position = start}, halfExtents, {}, BodyMotion::Dynamic, {}, 0, 1.0f);
    const auto staticBody = physics.AddBox({}, halfExtents, BodyMotion::Static);
    REQUIRE(body != BodyHandle{});
    REQUIRE(staticBody != BodyHandle{});
    CHECK_FALSE(physics.ApplyTorque({}, torque, 0.03f));
    CHECK_FALSE(physics.ApplyTorque(staticBody, torque, 0.03f));
    CHECK_FALSE(physics.ApplyTorque(body, {}, 0.03f));
    CHECK_FALSE(physics.ApplyTorque(body, {0, std::numeric_limits<f32>::infinity(), 0}, 0.03f));
    CHECK_FALSE(physics.ApplyTorque(body, torque, 0.0f));
    CHECK_FALSE(physics.ApplyTorque(body, torque, std::numeric_limits<f32>::quiet_NaN()));
    REQUIRE(physics.ApplyTorque(body, torque, 0.03f));
    REQUIRE(physics.ApplyTorque(body, torque, 0.03f));

    const auto stepAndReadYaw = [&](const BodyHandle target)
    {
        REQUIRE(physics.Step(stepSeconds));
        const auto pose = physics.GetBodyTransform(target);
        REQUIRE(pose.has_value());
        CHECK(pose->Position.x == Catch::Approx(start.x));
        CHECK(pose->Position.z == Catch::Approx(start.z));
        return 2.0f * std::atan2(pose->Rotation.y, pose->Rotation.w);
    };
    const auto first = stepAndReadYaw(body);
    const auto second = stepAndReadYaw(body);
    const auto third = stepAndReadYaw(body);
    CHECK(first == Catch::Approx(0.024f).margin(0.0002f));
    CHECK(second - first == Catch::Approx(0.036f).margin(0.0002f));
    CHECK(third - second == Catch::Approx(second - first).margin(0.0002f));

    REQUIRE(physics.ApplyTorque(body, torque, 1.0f));
    REQUIRE(physics.ResetBodyMotion(body));
    CHECK(stepAndReadYaw(body) == Catch::Approx(third).margin(0.0001f));
    REQUIRE(physics.ApplyTorque(body, torque, 1.0f));
    REQUIRE(physics.RemoveBody(body));
    CHECK_FALSE(physics.ApplyTorque(body, torque, 1.0f));
    const auto replacement = physics.AddBox({.Position = start}, halfExtents, {}, BodyMotion::Dynamic, {}, 0, 1.0f);
    REQUIRE(replacement != BodyHandle{});
    CHECK(stepAndReadYaw(replacement) == 0.0f);
}
