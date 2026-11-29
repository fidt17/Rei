#include "pch.h"

#include "catch_amalgamated.hpp"
#include "glm/gtc/constants.hpp"
#include "Modules/Physics/PhysicsSimulation.h"

#include <algorithm>
#include <limits>

using namespace rei;
using namespace rei::physics;
using rei::physics::internal::PhysicsSimulation;
using rei::physics::internal::SimulationOverlapHit;

TEST_CASE("CapsuleCast fits an opening upright and hits its edge when turned", "[native][physics-service][physics-capsulecast]")
{
    PhysicsSimulation physics;
    REQUIRE(physics.ConfigureCollisionLayers(R"({"layers":[{"id":8,"name":"Door Frame"}],"disabled":[]})"));
    const auto right = physics.AddBox({.Position = {0.95f, 0, 0}}, {0.3f, 1.5f, 0.2f}, BodyMotion::Static, 8);
    const auto left = physics.AddBox({.Position = {-1.05f, 0, 0}}, {0.3f, 1.5f, 0.2f}, BodyMotion::Static, 8);
    REQUIRE(right != BodyHandle{});
    REQUIRE(left != BodyHandle{});
    const ecs::Entity door{42, 1};
    physics.GetSyncContext().RegisterCollider(right, door, 7312);

    const math::Ray ray{{0, 0, -3}, {0, 0, 2}};
    constexpr glm::quat upright{1, 0, 0, 0};
    const auto sideways = glm::angleAxis(-glm::half_pi<f32>(), glm::vec3(0, 0, 1));
    CHECK_FALSE(physics.CapsuleCast(ray, 0.4f, 1.6f, upright, 6, {"Door Frame"}));
    CHECK_FALSE(physics.CapsuleCast(ray, 0.4f, 1.6f, sideways, 2, {"Door Frame"}));
    CHECK_FALSE(physics.CapsuleCast(ray, 0.4f, 1.6f, sideways, 6, {"Default", "door frame"}));
    CHECK_FALSE(physics.CapsuleCast(ray, 0.4f, 1.6f, sideways, 6, {}));

    const auto hit = physics.CapsuleCast(ray, 0.4f, 1.6f, sideways, 6, {"Missing", "Door Frame"});
    REQUIRE(hit.has_value());
    CHECK(hit->Body == right);
    CHECK(hit->Entity == door);
    CHECK(hit->Distance == Catch::Approx(2.488f).margin(0.025f));
    CHECK(hit->Position.x == Catch::Approx(0.65f).margin(0.025f));
    CHECK(hit->Position.z == Catch::Approx(-0.2f).margin(0.025f));
    CHECK(hit->Normal.Length() == Catch::Approx(1.0f));
    CHECK(hit->Normal.z < -0.6f);
}

TEST_CASE("CapsuleCast honors Ignore Raycast and handles overlaps and invalid input", "[native][physics-service][physics-capsulecast]")
{
    PhysicsSimulation physics;
    constexpr auto ignored = CollisionLayerConfiguration::IGNORE_RAYCAST_LAYER;
    const auto body = physics.AddBox({}, {1, 1, 1}, BodyMotion::Static, ignored);
    REQUIRE(body != BodyHandle{});

    constexpr glm::quat upright{1, 0, 0, 0};
    const math::Ray overlap{{0, 1.3f, 0}, {0, -1, 0}};
    CHECK_FALSE(physics.CapsuleCast(overlap, 0.5f, 1.6f, upright, 4));
    const auto hit = physics.CapsuleCast(overlap, 0.5f, 1.6f, upright, 4, {"Ignore Raycast"});
    REQUIRE(hit.has_value());
    CHECK(hit->Body == body);
    CHECK(hit->Distance == 0.0f);
    CHECK(hit->Position.y == Catch::Approx(1.0f).margin(0.002f));

    const math::Ray fromAbove{{0, 3, 0}, {0, -1, 0}};
    const auto spherical = physics.CapsuleCast(fromAbove, 0.5f, 1.0f, upright, 4, {"Ignore Raycast"});
    REQUIRE(spherical.has_value());
    CHECK(spherical->Distance == Catch::Approx(1.5f).margin(0.002f));

    CHECK_FALSE(physics.CapsuleCast(overlap, 0, 1.6f, upright, 4, {"Ignore Raycast"}));
    CHECK_FALSE(physics.CapsuleCast(overlap, 0.5f, 0.9f, upright, 4, {"Ignore Raycast"}));
    CHECK_FALSE(physics.CapsuleCast(overlap, 0.5f, std::numeric_limits<f32>::infinity(), upright, 4, {"Ignore Raycast"}));
    CHECK_FALSE(physics.CapsuleCast(overlap, 0.5f, 1.6f, {0, 0, 0, 0}, 4, {"Ignore Raycast"}));
    CHECK_FALSE(physics.CapsuleCast(overlap, 0.5f, 1.6f, upright, 0, {"Ignore Raycast"}));
    CHECK_FALSE(physics.CapsuleCast({overlap.Origin, {}}, 0.5f, 1.6f, upright, 4, {"Ignore Raycast"}));
}


TEST_CASE("OverlapCapsule finds intersecting colliders once and filters by layer name", "[native][physics-service][physics-capsuleoverlap]")
{
    PhysicsSimulation physics;
    REQUIRE(physics.ConfigureCollisionLayers(R"({"layers":[{"id":8,"name":"Door Frame"}],"disabled":[[0,8]]})"));
    const auto right = physics.AddBox({.Position = {0.95f, 0, 0}}, {0.3f, 1.5f, 0.2f}, BodyMotion::Static, 8);
    const auto ignoredTrigger = physics.AddBody({.Position = {-0.95f, 0, 0}}, BoxShape{{0.3f, 1.5f, 0.2f}, {}},
        BodyMotion::Static, {}, CollisionLayerConfiguration::IGNORE_RAYCAST_LAYER, {}, true);
    REQUIRE(right != BodyHandle{});
    REQUIRE(ignoredTrigger != BodyHandle{});
    const ecs::Entity frame{42, 1};
    physics.GetSyncContext().RegisterCollider(right, frame, 7312);

    constexpr glm::quat upright{1, 0, 0, 0};
    const auto sideways = glm::angleAxis(glm::half_pi<f32>(), glm::vec3(0, 0, 1));
    CHECK(physics.OverlapCapsule({}, 0.4f, 1.6f, upright).empty());
    const auto all = physics.OverlapCapsule({}, 0.4f, 1.6f, sideways);
    REQUIRE(all.size() == 2);
    CHECK(std::ranges::any_of(all, [&](const SimulationOverlapHit& hit) { return hit.Body == ignoredTrigger; }));
    CHECK(std::ranges::any_of(all, [&](const SimulationOverlapHit& hit) { return hit.Body == right && hit.Entity == frame; }));

    const auto frameOnly = physics.OverlapCapsule({}, 0.4f, 1.6f, sideways, {"Door Frame", "Door Frame", "Unknown"});
    REQUIRE(frameOnly.size() == 1);
    CHECK(frameOnly[0].Body == right);
    CHECK(frameOnly[0].Entity == frame);
    CHECK(physics.OverlapCapsule({}, 0.4f, 1.6f, sideways, {"Default", "door frame"}).empty());
    CHECK(physics.OverlapCapsule({}, 0.4f, 1.6f, sideways, {}).empty());

    REQUIRE(physics.RemoveBody(right));
    CHECK(physics.OverlapCapsule({}, 0.4f, 1.6f, sideways, {"Door Frame"}).empty());
}

TEST_CASE("OverlapCapsule treats diameter height as a sphere and rejects invalid inputs", "[native][physics-service][physics-capsuleoverlap]")
{
    PhysicsSimulation physics;
    const auto body = physics.AddBox({.Position = {0, 0.55f, 0}}, {0.1f, 0.1f, 0.1f}, BodyMotion::Static);
    REQUIRE(body != BodyHandle{});
    constexpr glm::quat upright{1, 0, 0, 0};
    const auto hits = physics.OverlapCapsule({}, 0.5f, 1.0f, upright, {"Default"});
    REQUIRE(hits.size() == 1);
    CHECK(hits[0].Body == body);
    CHECK(hits[0].Entity == ecs::NULL_ENTITY);

    const auto infinity = std::numeric_limits<f32>::infinity();
    CHECK(physics.OverlapCapsule({}, 0, 1.0f, upright).empty());
    CHECK(physics.OverlapCapsule({}, 0.5f, 0.99f, upright).empty());
    CHECK(physics.OverlapCapsule({}, 0.5f, infinity, upright).empty());
    CHECK(physics.OverlapCapsule({0, infinity, 0}, 0.5f, 1.0f, upright).empty());
    CHECK(physics.OverlapCapsule({}, 0.5f, 1.0f, {0, 0, 0, 0}).empty());
}
