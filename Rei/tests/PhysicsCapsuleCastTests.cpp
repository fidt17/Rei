#include "pch.h"

#include "catch_amalgamated.hpp"
#include "glm/gtc/constants.hpp"
#include "Modules/Physics/PhysicsService.h"

#include <limits>

using namespace rei;
using namespace rei::physics;

TEST_CASE("CapsuleCast fits an opening upright and hits its edge when turned", "[native][physics-service][physics-capsulecast]")
{
    PhysicsService physics;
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
    PhysicsService physics;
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
