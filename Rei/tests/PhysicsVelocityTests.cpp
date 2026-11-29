#include "pch.h"
#include "Modules/Physics/Bodies/StaticBoxSettings.h"
#include "Modules/Physics/PhysicsSimulation.h"
#include "catch_amalgamated.hpp"
#include "rei_behaviours/transformation/Transform.h"
#include <cmath>
#include <limits>

using namespace rei;
using namespace rei::physics;
using rei::physics::internal::PhysicsSimulation;

TEST_CASE("Setting body velocities replaces both values and preserves scheduled loads", "[native][physics-service][physics-velocity]")
{
    PhysicsSimulation physics;
    const auto body = physics.AddBox({.Position = {0, 5, 0}}, {0.5f, 0.5f, 0.5f}, {}, BodyMotion::Dynamic, {}, 0, 1.0f);
    const auto fixed = physics.AddBox({}, {0.5f, 0.5f, 0.5f}, BodyMotion::Static);
    REQUIRE(body != BodyHandle{});
    REQUIRE(fixed != BodyHandle{});
    CHECK_FALSE(physics.SetBodyVelocity({}, {}));
    CHECK_FALSE(physics.SetBodyVelocity(fixed, {}));
    REQUIRE(physics.SetBodyVelocity(body, {.Linear = {-2, 0, 1}, .Angular = {1, 3, -2}}));
    const auto before = physics.GetBodyVelocity(body);
    REQUIRE(before.has_value());
    CHECK(before->Linear.x == -2.0f);
    CHECK(before->Linear.z == 1.0f);
    CHECK(before->Angular.x == 1.0f);
    CHECK(before->Angular.y == 3.0f);
    CHECK(before->Angular.z == -2.0f);

    constexpr auto invalid = std::numeric_limits<f32>::quiet_NaN();
    CHECK_FALSE(physics.SetBodyVelocity(body, {.Linear = {invalid, 0, 0}}));
    CHECK_FALSE(physics.SetBodyVelocity(body, {.Angular = {0, invalid, 0}}));
    const auto afterInvalid = physics.GetBodyVelocity(body);
    REQUIRE(afterInvalid.has_value());
    CHECK(afterInvalid->Linear.x == before->Linear.x);
    CHECK(afterInvalid->Angular.y == before->Angular.y);

    REQUIRE(physics.ApplyForce(body, {4, 0, 0}, 0.5f));
    REQUIRE(physics.ApplyTorque(body, {0, 2, 0}, 0.5f));
    REQUIRE(physics.SetBodyVelocity(body, {}));
    const auto stopped = physics.GetBodyVelocity(body);
    REQUIRE(stopped.has_value());
    CHECK(stopped->Linear.Length() == 0.0f);
    CHECK(stopped->Angular.Length() == 0.0f);
    REQUIRE(physics.Step(0.02f));
    const auto next = physics.GetBodyVelocity(body);
    REQUIRE(next.has_value());
    CHECK(next->Linear.x == Catch::Approx(0.08f).margin(0.001f));
    CHECK(next->Angular.y == Catch::Approx(0.24f).margin(0.001f));

    REQUIRE(physics.RemoveBody(body));
    CHECK_FALSE(physics.SetBodyVelocity(body, {}));
}

TEST_CASE("An angular impulse changes rotation speed from the first step", "[native][physics-service][physics-angular-impulse]")
{
    PhysicsSimulation physics;
    constexpr f32 stepSeconds = 0.02f;
    const math::Vector3 halfExtents{0.5f, 0.5f, 0.5f};
    const math::Vector3 impulseStart{2, 5, 3};
    const math::Vector3 torqueStart{-2, 5, 3};
    const math::Vector3 impulse{0, 0.5f, 0};
    const auto impulseBody = physics.AddBox({.Position = impulseStart}, halfExtents, {}, BodyMotion::Dynamic, {}, 0, 1.0f);
    const auto torqueBody = physics.AddBox({.Position = torqueStart}, halfExtents, {}, BodyMotion::Dynamic, {}, 0, 1.0f);
    const auto staticBody = physics.AddBox({}, halfExtents, BodyMotion::Static);
    REQUIRE(impulseBody != BodyHandle{});
    REQUIRE(torqueBody != BodyHandle{});
    REQUIRE(staticBody != BodyHandle{});
    CHECK_FALSE(physics.ApplyAngularImpulse({}, impulse));
    CHECK_FALSE(physics.ApplyAngularImpulse(staticBody, impulse));
    CHECK_FALSE(physics.ApplyAngularImpulse(impulseBody, {}));
    CHECK_FALSE(physics.ApplyAngularImpulse(impulseBody, {0, std::numeric_limits<f32>::quiet_NaN(), 0}));

    REQUIRE(physics.ApplyAngularImpulse(impulseBody, impulse));
    REQUIRE(physics.ApplyTorque(torqueBody, impulse / 0.1f, 0.1f));

    const auto readYaw = [&](const BodyHandle body, const math::Vector3& start)
    {
        const auto pose = physics.GetBodyTransform(body);
        REQUIRE(pose.has_value());
        CHECK(pose->Position.x == Catch::Approx(start.x));
        CHECK(pose->Position.z == Catch::Approx(start.z));
        return 2.0f * std::atan2(pose->Rotation.y, pose->Rotation.w);
    };

    REQUIRE(physics.Step(stepSeconds));
    const f32 impulseFirst = readYaw(impulseBody, impulseStart);
    const f32 torqueFirst = readYaw(torqueBody, torqueStart);
    CHECK(impulseFirst == Catch::Approx(0.06f).margin(0.001f));
    CHECK(torqueFirst == Catch::Approx(0.012f).margin(0.001f));

    for (i32 step = 0; step < 4; ++step) REQUIRE(physics.Step(stepSeconds));
    const f32 impulseBeforeCoast = readYaw(impulseBody, impulseStart);
    const f32 torqueBeforeCoast = readYaw(torqueBody, torqueStart);
    REQUIRE(physics.Step(stepSeconds));
    const f32 impulseCoast = readYaw(impulseBody, impulseStart) - impulseBeforeCoast;
    const f32 torqueCoast = readYaw(torqueBody, torqueStart) - torqueBeforeCoast;
    CHECK(impulseCoast == Catch::Approx(impulseFirst).margin(0.001f));
    CHECK(torqueCoast == Catch::Approx(impulseCoast).margin(0.001f));

    REQUIRE(physics.ResetBodyMotion(impulseBody));
    const f32 yawAfterReset = readYaw(impulseBody, impulseStart);
    REQUIRE(physics.Step(stepSeconds));
    CHECK(readYaw(impulseBody, impulseStart) == Catch::Approx(yawAfterReset));
}

TEST_CASE("Resetting a body's motion preserves its world pose", "[native][physics-service][physics-reset]")
{
    PhysicsSimulation physics;
    const auto obstacle = physics.AddStaticBox({.Transform = {.Position = {1.4f, 9, 0.6f}}, .HalfExtents = {0.25f, 2, 0.25f}});
    const auto body = physics.AddBox({.Position = {0, 9, 0}}, {0.5f, 0.5f, 0.5f}, BodyMotion::Dynamic);
    REQUIRE(obstacle != BodyHandle{});
    REQUIRE(body != BodyHandle{});
    CHECK_FALSE(physics.ResetBodyMotion(obstacle));
    CHECK_FALSE(physics.ResetBodyMotion({}));
    REQUIRE(physics.ApplyImpulse(body, {9600, 0, 0}));
    for (i32 step = 0; step < 16; ++step) REQUIRE(physics.Step(1.0f / 60.0f));
    const auto before = physics.GetBodyTransform(body);
    REQUIRE(before.has_value());
    CHECK(std::abs(before->Rotation.w) < 0.999f);

    // Move clear of the obstacle without clearing the velocity from the collision.
    const BodyTransform start{.Position = {-4, 8, 2}, .Rotation = before->Rotation};
    REQUIRE(physics.SetBodyTransform(body, start));
    REQUIRE(physics.ResetBodyMotion(body));
    const auto reset = physics.GetBodyTransform(body);
    REQUIRE(reset.has_value());
    CHECK(glm::vec3(reset->Position) == glm::vec3(start.Position));
    CHECK(std::abs(glm::dot(reset->Rotation, start.Rotation)) == Catch::Approx(1.0f));
    for (i32 step = 0; step < 12; ++step) REQUIRE(physics.Step(1.0f / 60.0f));
    const auto after = physics.GetBodyTransform(body);
    REQUIRE(after.has_value());
    CHECK(after->Position.x == Catch::Approx(start.Position.x));
    CHECK(after->Position.z == Catch::Approx(start.Position.z));
    CHECK(after->Position.y == Catch::Approx(7.79f).margin(0.02f));
    CHECK(std::abs(glm::dot(after->Rotation, start.Rotation)) == Catch::Approx(1.0f));
}
