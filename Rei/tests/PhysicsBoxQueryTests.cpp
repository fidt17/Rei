#include "pch.h"

#include "catch_amalgamated.hpp"
#include "Modules/Physics/PhysicsSimulation.h"

#include <algorithm>
#include <limits>

using namespace rei;
using namespace rei::physics;
using rei::physics::internal::PhysicsSimulation;
using rei::physics::internal::SimulationOverlapHit;

TEST_CASE("BoxCast fits an opening straight but clips a jamb when turned", "[native][physics-service][physics-boxcast]")
{
    PhysicsSimulation physics;
    REQUIRE(physics.ConfigureCollisionLayers(R"({"layers":[{"id":8,"name":"Door Frame"}],"disabled":[]})"));
    const auto left = physics.AddBox({.Position = {-1.05f, 0, 0}}, {0.25f, 1.3f, 0.2f}, BodyMotion::Static, 8);
    const auto right = physics.AddBox({.Position = {1.05f, 0, 0}}, {0.25f, 1.3f, 0.2f}, BodyMotion::Static, 8);
    REQUIRE(left != BodyHandle{});
    REQUIRE(right != BodyHandle{});
    const ecs::Entity jamb{42, 1};
    physics.GetSyncContext().RegisterCollider(right, jamb, 7312);

    const math::Ray ray{{0, 0, -4}, {0, 0, 3}};
    const math::Vector3 halfExtents{0.55f, 0.7f, 1.15f};
    constexpr glm::quat straight{1, 0, 0, 0};
    const auto turned = glm::angleAxis(glm::radians(35.0f), glm::vec3(0, 1, 0));
    CHECK_FALSE(physics.BoxCast(ray, halfExtents, straight, 8, {"Door Frame"}));
    CHECK_FALSE(physics.BoxCast(ray, halfExtents, turned, 2, {"Door Frame"}));
    CHECK_FALSE(physics.BoxCast(ray, halfExtents, turned, 8, {"Default", "door frame"}));
    CHECK_FALSE(physics.BoxCast(ray, halfExtents, turned, 8, {}));

    const auto hit = physics.BoxCast(ray, halfExtents, turned, 8, {"Unknown", "Door Frame"});
    REQUIRE(hit.has_value());
    CHECK(hit->Body == right);
    CHECK(hit->Entity == jamb);
    CHECK(hit->Distance > 2.0f);
    CHECK(hit->Distance < 4.0f);
    CHECK(hit->Position.x >= 0.79f);
    CHECK(hit->Position.z == Catch::Approx(-0.2f).margin(0.03f));
    CHECK(hit->Normal.Length() == Catch::Approx(1.0f));
}

TEST_CASE("BoxCast filters Ignore Raycast and detects initial overlaps", "[native][physics-service][physics-boxcast]")
{
    PhysicsSimulation physics;
    constexpr auto ignoredLayer = CollisionLayerConfiguration::IGNORE_RAYCAST_LAYER;
    const auto nearby = physics.AddBox({}, {1, 1, 0.5f}, BodyMotion::Static, ignoredLayer);
    const auto distant = physics.AddBox({.Position = {0, 0, 3}}, {1, 1, 0.5f}, BodyMotion::Static);
    REQUIRE(nearby != BodyHandle{});
    REQUIRE(distant != BodyHandle{});

    constexpr glm::quat straight{1, 0, 0, 0};
    const math::Vector3 halfExtents{0.5f, 0.6f, 0.4f};
    const math::Ray ray{{0, 0, -3}, {0, 0, 1}};
    const auto defaultHit = physics.BoxCast(ray, halfExtents, straight, 7);
    REQUIRE(defaultHit.has_value());
    CHECK(defaultHit->Body == distant);
    CHECK(defaultHit->Distance == Catch::Approx(5.1f).margin(0.002f));

    const auto explicitHit = physics.BoxCast(ray, halfExtents, straight, 7, {"Default", "Ignore Raycast"});
    REQUIRE(explicitHit.has_value());
    CHECK(explicitHit->Body == nearby);
    CHECK(explicitHit->Distance == Catch::Approx(2.1f).margin(0.002f));
    CHECK(explicitHit->Position.z == Catch::Approx(-0.5f).margin(0.002f));
    CHECK(explicitHit->Normal.z == Catch::Approx(-1.0f));

    const math::Ray overlap{{0, 0, -0.6f}, {0, 0, 1}};
    const auto initialHit = physics.BoxCast(overlap, halfExtents, straight, 7, {"Ignore Raycast"});
    REQUIRE(initialHit.has_value());
    CHECK(initialHit->Body == nearby);
    CHECK(initialHit->Distance == 0.0f);

    CHECK_FALSE(physics.BoxCast(ray, {0, 1, 1}, straight, 7));
    CHECK_FALSE(physics.BoxCast(ray, {1, -1, 1}, straight, 7));
    CHECK_FALSE(physics.BoxCast(ray, {1, 1, std::numeric_limits<f32>::infinity()}, straight, 7));
    CHECK_FALSE(physics.BoxCast(ray, halfExtents, {0, 0, 0, 0}, 7));
    CHECK_FALSE(physics.BoxCast(ray, halfExtents, straight, 0));
    CHECK_FALSE(physics.BoxCast({ray.Origin, {}}, halfExtents, straight, 7));
}

TEST_CASE("OverlapBox uses box orientation and returns unique colliders on matching layers", "[native][physics-service][physics-boxoverlap]")
{
    PhysicsSimulation physics;
    REQUIRE(physics.ConfigureCollisionLayers(R"({"layers":[{"id":8,"name":"Door Frame"}],"disabled":[[0,8]]})"));
    const auto jamb = physics.AddBox({.Position = {1.05f, 0, 0}}, {0.25f, 1.3f, 1.0f}, BodyMotion::Static, 8);
    const auto sensor = physics.AddBody({.Position = {-1.05f, 0, 0}}, BoxShape{{0.25f, 1.3f, 1.0f}, {}},
        BodyMotion::Static, {}, CollisionLayerConfiguration::IGNORE_RAYCAST_LAYER, {}, true);
    REQUIRE(jamb != BodyHandle{});
    REQUIRE(sensor != BodyHandle{});
    const ecs::Entity owner{42, 1};
    physics.GetSyncContext().RegisterCollider(jamb, owner, 7312);

    const math::Vector3 halfExtents{0.55f, 0.7f, 1.15f};
    constexpr glm::quat straight{1, 0, 0, 0};
    const auto turned = glm::angleAxis(glm::radians(35.0f), glm::vec3(0, 1, 0));
    const math::Vector3 center{0, 0, 0};
    CHECK(physics.OverlapBox(center, halfExtents, straight).empty());

    const auto hits = physics.OverlapBox(center, halfExtents, turned);
    REQUIRE(hits.size() == 2);
    CHECK(std::ranges::any_of(hits, [&](const SimulationOverlapHit& hit) { return hit.Body == sensor; }));
    CHECK(std::ranges::any_of(hits, [&](const SimulationOverlapHit& hit) { return hit.Body == jamb && hit.Entity == owner; }));
    const auto frameOnly = physics.OverlapBox(center, halfExtents, turned, {"Door Frame", "Door Frame", "Unknown"});
    REQUIRE(frameOnly.size() == 1);
    CHECK(frameOnly.front().Body == jamb);
    CHECK(physics.OverlapBox(center, halfExtents, turned, {"Default", "door frame"}).empty());
    CHECK(physics.OverlapBox(center, halfExtents, turned, {}).empty());
    REQUIRE(physics.RemoveBody(jamb));
    CHECK(physics.OverlapBox(center, halfExtents, turned, {"Door Frame"}).empty());
}

TEST_CASE("OverlapBox rejects invalid centers dimensions and orientations", "[native][physics-service][physics-boxoverlap]")
{
    PhysicsSimulation physics;
    const auto body = physics.AddBox({}, {1, 1, 1}, BodyMotion::Static);
    REQUIRE(body != BodyHandle{});
    constexpr glm::quat straight{1, 0, 0, 0};
    const auto hit = physics.OverlapBox({}, {0.5f, 0.5f, 0.5f}, straight, {"Default"});
    REQUIRE(hit.size() == 1);
    CHECK(hit.front().Body == body);
    CHECK(hit.front().Entity == ecs::NULL_ENTITY);
    const auto infinity = std::numeric_limits<f32>::infinity();
    CHECK(physics.OverlapBox({0, infinity, 0}, {1, 1, 1}, straight).empty());
    CHECK(physics.OverlapBox({}, {1, 0, 1}, straight).empty());
    CHECK(physics.OverlapBox({}, {1, -1, 1}, straight).empty());
    CHECK(physics.OverlapBox({}, {1, 1, infinity}, straight).empty());
    CHECK(physics.OverlapBox({}, {1, 1, 1}, {0, 0, 0, 0}).empty());
}
