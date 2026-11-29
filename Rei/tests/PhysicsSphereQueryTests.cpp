#include "pch.h"
#include "Modules/Physics/PhysicsSimulation.h"
#include "catch_amalgamated.hpp"
#include <limits>

using namespace rei;
using namespace rei::physics;
using rei::physics::internal::PhysicsSimulation;
using rei::physics::internal::SimulationOverlapHit;

TEST_CASE("SphereCast catches a step edge missed by a ray", "[native][physics-service][physics-spherecast]")
{
    PhysicsSimulation physics;
    REQUIRE(physics.ConfigureCollisionLayers(R"({"layers":[{"id":8,"name":"Steps"}],"disabled":[]})"));
    const BodyTransform stepPose{.Position = {10, 0, 0}};
    const auto step = physics.AddBox(stepPose, {1, 0.25f, 1}, BodyMotion::Static, 8);
    REQUIRE(step != BodyHandle{});

    const math::Ray ray{{11.25f, 3, 0}, {0, -2, 0}};
    CHECK_FALSE(physics.Raycast(ray, 4, {"Steps"}).has_value());
    CHECK_FALSE(physics.SphereCast(ray, 0.5f, 2, {"Steps"}).has_value());
    CHECK_FALSE(physics.SphereCast(ray, 0.5f, 4, {"Default"}).has_value());
    const auto edgeHit = physics.SphereCast(ray, 0.5f, 4, {"Steps"});
    REQUIRE(edgeHit.has_value());
    CHECK(edgeHit->Body == step);
    CHECK(edgeHit->Position.x == Catch::Approx(11.0f).margin(0.08f));
    CHECK(edgeHit->Position.y == Catch::Approx(0.25f).margin(0.08f));
    CHECK(edgeHit->Distance == Catch::Approx(2.32f).margin(0.08f));
    CHECK(edgeHit->Normal.Length() == Catch::Approx(1.0f));
    CHECK(edgeHit->Normal.x > 0.25f);
    CHECK(edgeHit->Normal.y > 0.6f);

    const auto faceHit = physics.SphereCast({{10, 3, 0}, {0, -1, 0}}, 0.5f, 4);
    REQUIRE(faceHit.has_value());
    CHECK(faceHit->Position.y == Catch::Approx(0.25f).margin(0.001f));
    CHECK(faceHit->Distance == Catch::Approx(2.25f).margin(0.001f));
    CHECK(faceHit->Normal.y == Catch::Approx(1.0f));
}

TEST_CASE("SphereCast filters Ignore Raycast and reports initial overlaps at zero distance", "[native][physics-service][physics-spherecast]")
{
    PhysicsSimulation physics;
    constexpr auto ignoredLayer = CollisionLayerConfiguration::IGNORE_RAYCAST_LAYER;
    const auto body = physics.AddBox({}, {1, 1, 1}, BodyMotion::Static, ignoredLayer);
    REQUIRE(body != BodyHandle{});
    const math::Ray ray{{0, 1.2f, 0}, {0, -1, 0}};
    CHECK_FALSE(physics.SphereCast(ray, 0.5f, 4).has_value());
    CHECK_FALSE(physics.SphereCast(ray, 0.0f, 4, {"Ignore Raycast"}).has_value());
    CHECK_FALSE(physics.SphereCast(ray, -1, 4, {"Ignore Raycast"}).has_value());
    CHECK_FALSE(physics.SphereCast(ray, std::numeric_limits<f32>::infinity(), 4, {"Ignore Raycast"}).has_value());
    const auto hit = physics.SphereCast(ray, 0.5f, 4, {"Ignore Raycast"});
    REQUIRE(hit.has_value());
    CHECK(hit->Body == body);
    CHECK(hit->Distance == 0.0f);
    CHECK(hit->Position.y == Catch::Approx(1.0f).margin(0.001f));
    CHECK(hit->Normal.y == Catch::Approx(1.0f));
}

TEST_CASE("OverlapSphere finds nearby bodies and filters them by layer name", "[native][physics-service][physics-overlap]")
{
    PhysicsSimulation physics;
    REQUIRE(physics.ConfigureCollisionLayers(R"({"layers":[{"id":8,"name":"Nearby"}],"disabled":[[0,8]]})"));
    const auto nearDefault = physics.AddBox({.Position = {-0.5f, 0, 0}}, {0.2f, 0.2f, 0.2f}, BodyMotion::Static);
    const auto nearCustom = physics.AddBody({.Position = {1.15f, 0, 0}}, SphereShape{0.25f, {}}, BodyMotion::Static, {}, 8);
    const auto nearTrigger = physics.AddBody({.Position = {0, 0, 0.5f}}, BoxShape{{0.2f, 0.2f, 0.2f}, {}},
        BodyMotion::Static, {}, CollisionLayerConfiguration::IGNORE_RAYCAST_LAYER, {}, true);
    const auto outsideSphere = physics.AddBox({.Position = {1.05f, 1.05f, 0}}, {0.1f, 0.1f, 0.1f}, BodyMotion::Static);
    REQUIRE(nearDefault != BodyHandle{});
    REQUIRE(nearCustom != BodyHandle{});
    REQUIRE(nearTrigger != BodyHandle{});
    REQUIRE(outsideSphere != BodyHandle{});

    const auto all = physics.OverlapSphere({}, 1);
    REQUIRE(all.size() == 3);
    CHECK(std::ranges::any_of(all, [&](const SimulationOverlapHit& hit) { return hit.Body == nearDefault; }));
    CHECK(std::ranges::any_of(all, [&](const SimulationOverlapHit& hit) { return hit.Body == nearCustom; }));
    CHECK(std::ranges::any_of(all, [&](const SimulationOverlapHit& hit) { return hit.Body == nearTrigger; }));
    CHECK(std::ranges::all_of(all, [](const SimulationOverlapHit& hit) { return hit.Entity == ecs::NULL_ENTITY; }));

    const auto filtered = physics.OverlapSphere({}, 1, {"Nearby", "Nearby", "Unknown"});
    REQUIRE(filtered.size() == 1);
    CHECK(filtered.front().Body == nearCustom);
    CHECK(physics.OverlapSphere({}, 1, {}).empty());
    CHECK(physics.OverlapSphere({}, 1, {"Unknown"}).empty());
    CHECK(physics.OverlapSphere({}, 0).empty());
    CHECK(physics.OverlapSphere({}, -1).empty());
    CHECK(physics.OverlapSphere({}, std::numeric_limits<f32>::infinity()).empty());
    CHECK(physics.OverlapSphere({std::numeric_limits<f32>::quiet_NaN(), 0, 0}, 1).empty());

    REQUIRE(physics.RemoveBody(nearCustom));
    CHECK(physics.OverlapSphere({}, 1, {"Nearby"}).empty());
}
