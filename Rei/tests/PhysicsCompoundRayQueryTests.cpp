#include "pch.h"
#include "catch_amalgamated.hpp"
#include "Modules/Physics/PhysicsSimulation.h"

using namespace rei;
using namespace rei::physics;
using rei::physics::internal::PhysicsSimulation;

TEST_CASE("RaycastAll returns ordered individual shapes and respects named layers", "[native][physics-service][physics-compound]")
{
    PhysicsSimulation physics;
    constexpr glm::quat rotation{1, 0, 0, 0};
    const BoxShape box{{0.5f, 0.5f, 0.5f}, {}};
    const auto standaloneBody = physics.AddBody({.Position = {6, 0, 0}}, box, BodyMotion::Static);
    const auto compound = physics.AddBody({}, CompoundShape{{{box, {4, 0, 0}, rotation, 1}, {box, {2, 0, 0}, rotation, 2}}}, BodyMotion::Static);
    const auto ignored = physics.AddBox({.Position = {1, 0, 0}}, box.HalfExtents, BodyMotion::Static, 2);
    REQUIRE(standaloneBody != BodyHandle{});
    REQUIRE(compound != BodyHandle{});
    REQUIRE(ignored != BodyHandle{});
    const ecs::Entity root{10, 1}, front{11, 1}, back{12, 1}, standalone{13, 1};
    physics.GetSyncContext().RegisterCompound(compound, root, {{1, {back}}, {2, {front}}});
    physics.GetSyncContext().RegisterCollider(standaloneBody, standalone, 7312);

    const math::Ray ray{{}, {3, 0, 0}};
    const auto hits = physics.RaycastAll(ray, 5.5f);
    REQUIRE(hits.size() == 3);
    CHECK(hits[0].Entity == front);
    CHECK(hits[1].Entity == back);
    CHECK(hits[2].Entity == standalone);
    CHECK(hits[0].Body == compound);
    CHECK(hits[1].Body == compound);
    CHECK(hits[2].Body == standaloneBody);
    CHECK(hits[0].Distance == Catch::Approx(1.5f));
    CHECK(hits[1].Distance == Catch::Approx(3.5f));
    CHECK(hits[2].Distance == Catch::Approx(5.5f));
    CHECK(hits[0].Position.x == Catch::Approx(1.5f));
    CHECK(hits[0].Normal.x == Catch::Approx(-1.0f));
    CHECK(physics.RaycastAll(ray, 5.49f, {"Default"}).size() == 2);
    const auto explicitIgnored = physics.RaycastAll(ray, 8, {"Ignore Raycast"});
    REQUIRE(explicitIgnored.size() == 1);
    CHECK(explicitIgnored.front().Body == ignored);
    CHECK(physics.RaycastAll(ray, 8, {"Missing"}).empty());
    CHECK(physics.RaycastAll({{}, {}}, 8).empty());
    const auto inside = physics.RaycastAll({{2, 0, 0}, {1, 0, 0}}, 1);
    REQUIRE(inside.size() == 1);
    CHECK(inside.front().Entity == front);
    CHECK(inside.front().Distance == 0);
    CHECK(inside.front().Normal.x == 0);
}
