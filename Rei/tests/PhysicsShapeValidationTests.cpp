#include "pch.h"
#include "Modules/Physics/PhysicsSimulation.h"
#include "support/PhysicsTestBox.h"
#include "catch_amalgamated.hpp"
#include "rei_behaviours/physics/SphereCollider.h"
#include <limits>

using namespace rei;
using namespace rei::physics;
using namespace rei::tests;
using rei::physics::internal::PhysicsSimulation;

TEST_CASE("Sphere radius and local center affect raycasts and resize in place", "[native][physics-service][physics-sphere]")
{
    SphereCollider collider;
    CHECK_FALSE(collider.SetBounds({}, -1.0f));
    REQUIRE(collider.SetBounds({0.5f, 0, 0}, 0.5f));
    const auto scaled = std::get<SphereShape>(collider.GetBodyShape({2, 1, 1}));
    CHECK(scaled.Radius == 1.0f);
    CHECK(scaled.Center.x == 1.0f);

    PhysicsSimulation physics;
    CHECK(physics.AddBody({}, SphereShape{0.0f, {}}, BodyMotion::Static) == BodyHandle{});
    const auto sphere = physics.AddBody({}, scaled, BodyMotion::Static);
    REQUIRE(sphere != BodyHandle{});
    CHECK_FALSE(physics.Raycast({{1.8f, 0.8f, -4}, {0, 0, 1}}, 8.0f));
    const auto before = physics.Raycast({{1, 0, -4}, {0, 0, 1}}, 8.0f);
    REQUIRE(before.has_value());
    CHECK(math::Vector3::Distance(before->Normal, {0, 0, -1}) < 1e-5f);
    CHECK(before->Body == sphere);
    CHECK(before->Distance == Catch::Approx(3.0f));
    REQUIRE(physics.SetBodyShape(sphere, SphereShape{0.5f, scaled.Center}));
    const auto after = physics.Raycast({{1, 0, -4}, {0, 0, 1}}, 8.0f);
    REQUIRE(after.has_value());
    CHECK(after->Body == sphere);
    CHECK(after->Distance == Catch::Approx(3.5f));
}

TEST_CASE("Physics service validates box geometry and reuses capacity without reusing handles", "[native][physics-service]")
{
    PhysicsSimulation physics(PhysicsSettings{.MaxBodies = 1, .ObjectLayerCount = 1});
    CHECK(physics.AddStaticBox({}) == BodyHandle{});

    auto invalid = BOX;
    invalid.HalfExtents.x = std::numeric_limits<f32>::infinity();
    CHECK(physics.AddStaticBox(invalid) == BodyHandle{});
    invalid = BOX;
    invalid.Layer = 1;
    CHECK(physics.AddStaticBox(invalid) == BodyHandle{});
    invalid = BOX;
    invalid.Transform.Position.x = std::numeric_limits<f32>::quiet_NaN();
    CHECK(physics.AddStaticBox(invalid) == BodyHandle{});
    const math::Vector3 invalidCenter{0, std::numeric_limits<f32>::infinity(), 0};
    CHECK(physics.AddBox(BOX.Transform, BOX.HalfExtents, invalidCenter, BodyMotion::Static) == BodyHandle{});

    const auto original = physics.AddStaticBox(BOX);
    REQUIRE(original != BodyHandle{});
    CHECK(physics.AddStaticBox(BOX) == BodyHandle{});
    CHECK_FALSE(physics.SetBoxHalfExtents(original, {0.0f, 1.0f, 1.0f}));
    CHECK_FALSE(physics.SetBoxShape(original, BOX.HalfExtents, invalidCenter));
    const auto originalHit = physics.Raycast({{-3.0f, 0.0f, 0.0f}, {1.0f, 0.0f, 0.0f}}, 10.0f);
    REQUIRE(originalHit.has_value());
    CHECK(originalHit->Body == original);
    CHECK(originalHit->Distance == Catch::Approx(2.5f));

    BodyTransform transform;
    transform.Rotation = {0.0f, 0.0f, 0.0f, 0.0f};
    CHECK_FALSE(physics.SetBodyTransform(original, transform));
    REQUIRE(physics.RemoveBody(original));
    CHECK_FALSE(physics.SetBoxHalfExtents(original, BOX.HalfExtents));

    const auto replacement = physics.AddStaticBox(BOX);
    REQUIRE(replacement != BodyHandle{});
    CHECK(replacement != original);
    CHECK_FALSE(physics.SetBodyTransform(original, {}));
    CHECK_FALSE(physics.RemoveBody(original));
    CHECK(physics.RemoveBody(replacement));
}

TEST_CASE("Capsule shape supports a spherical limit and rejects invalid dimensions", "[native][physics-service][physics-capsule]")
{
    PhysicsSimulation physics;
    const BodyTransform pose{.Position = {3, 0, 0}};
    CHECK(physics.AddBody(pose, CapsuleShape{0.0f, 1.0f, {}}, BodyMotion::Static) == BodyHandle{});
    CHECK(physics.AddBody(pose, CapsuleShape{0.5f, -1.0f, {}}, BodyMotion::Static) == BodyHandle{});
    const auto capsule = physics.AddBody(pose, CapsuleShape{0.5f, 1.0f, {0, 0.25f, 0}}, BodyMotion::Static);
    REQUIRE(capsule != BodyHandle{});
    const math::Ray ray{{3, 4, 0}, {0, -1, 0}};
    const auto hit = physics.Raycast(ray, 8);
    REQUIRE(hit.has_value());
    CHECK(hit->Distance == Catch::Approx(2.25f));
    CHECK(physics.SetBodyShape(capsule, CapsuleShape{0.5f, 0.0f, {0, 0.25f, 0}}));
    const auto shortened = physics.Raycast(ray, 8);
    REQUIRE(shortened.has_value());
    CHECK(shortened->Body == capsule);
    CHECK(shortened->Distance == Catch::Approx(3.25f));
}
