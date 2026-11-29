#include "pch.h"
#include "catch_amalgamated.hpp"
#include "Modules/Physics/PhysicsSimulation.h"

using namespace rei;
using namespace rei::physics;
using rei::physics::internal::PhysicsSimulation;
using rei::physics::internal::SimulationCastHit;

namespace
{
    constexpr glm::quat ROTATION{1, 0, 0, 0};
    constexpr f32 RADIUS = 0.2f;
    constexpr f32 HEIGHT = 0.8f;

    enum class Sweep { Sphere, Capsule, Box };

    std::vector<SimulationCastHit> CastAll(const PhysicsSimulation& physics, const Sweep sweep, const math::Ray& ray, const f32 distance,
        const std::optional<std::initializer_list<std::string_view>> layers = std::nullopt)
    {
        switch (sweep)
        {
        case Sweep::Sphere:
            return layers ? physics.SphereCastAll(ray, RADIUS, distance, *layers) : physics.SphereCastAll(ray, RADIUS, distance);
        case Sweep::Capsule:
            return layers ? physics.CapsuleCastAll(ray, RADIUS, HEIGHT, ROTATION, distance, *layers)
                : physics.CapsuleCastAll(ray, RADIUS, HEIGHT, ROTATION, distance);
        case Sweep::Box:
            return layers ? physics.BoxCastAll(ray, {RADIUS, RADIUS, RADIUS}, ROTATION, distance, *layers)
                : physics.BoxCastAll(ray, {RADIUS, RADIUS, RADIUS}, ROTATION, distance);
        }
        return {};
    }
}

TEST_CASE("Shape casts return ordered hits for compound children and standalone bodies", "[native][physics-service][physics-shape-cast-all]")
{
    const auto sweep = GENERATE(Sweep::Sphere, Sweep::Capsule, Sweep::Box);
    PhysicsSimulation physics;
    const BoxShape target{{0.5f, 0.5f, 0.5f}, {}};
    const auto standaloneBody = physics.AddBody({.Position = {6, 0, 0}}, target, BodyMotion::Static);
    const auto compound = physics.AddBody({}, CompoundShape{{{target, {2, 0, 0}, ROTATION, 1},
        {target, {4, 0, 0}, ROTATION, 2}}}, BodyMotion::Static);
    const auto ignored = physics.AddBox({.Position = {1, 0, 0}}, target.HalfExtents, BodyMotion::Static, 2);
    REQUIRE(standaloneBody != BodyHandle{});
    REQUIRE(compound != BodyHandle{});
    REQUIRE(ignored != BodyHandle{});
    const ecs::Entity root{10, 1}, first{11, 1}, second{12, 1}, last{13, 1};
    physics.GetSyncContext().RegisterCompound(compound, root, {{1, {first}}, {2, {second}}});
    physics.GetSyncContext().RegisterCollider(standaloneBody, last, 7312);

    const math::Ray ray{{}, {4, 0, 0}};
    const auto hits = CastAll(physics, sweep, ray, 8);
    REQUIRE(hits.size() == 3);
    CHECK(hits[0].Entity == first);
    CHECK(hits[1].Entity == second);
    CHECK(hits[2].Entity == last);
    CHECK(hits[0].Body == compound);
    CHECK(hits[1].Body == compound);
    CHECK(hits[2].Body == standaloneBody);
    CHECK(hits[0].Distance == Catch::Approx(1.3f).margin(0.002f));
    CHECK(hits[1].Distance == Catch::Approx(3.3f).margin(0.002f));
    CHECK(hits[2].Distance == Catch::Approx(5.3f).margin(0.002f));
    CHECK(hits[0].Position.x == Catch::Approx(1.5f).margin(0.002f));
    CHECK(hits[0].Normal.x == Catch::Approx(-1.0f).margin(0.002f));
    CHECK(CastAll(physics, sweep, ray, 5.25f, std::initializer_list<std::string_view>{"Default"}).size() == 2);

    const auto explicitIgnored = CastAll(physics, sweep, ray, 8, std::initializer_list<std::string_view>{"Ignore Raycast"});
    REQUIRE(explicitIgnored.size() == 1);
    CHECK(explicitIgnored[0].Body == ignored);
    CHECK(CastAll(physics, sweep, ray, 8, std::initializer_list<std::string_view>{"Missing"}).empty());
    CHECK(CastAll(physics, sweep, {{}, {}}, 8).empty());
    CHECK(CastAll(physics, sweep, ray, -1).empty());

    const auto inside = CastAll(physics, sweep, {{2.4f, 0, 0}, {1, 0, 0}}, 2.5f);
    REQUIRE(inside.size() == 2);
    CHECK(inside[0].Entity == first);
    CHECK(inside[0].Distance == 0.0f);
    CHECK(inside[1].Entity == second);
}

TEST_CASE("Shape cast variants reject invalid geometry and a capsule with no cylinder uses a sphere", "[native][physics-service][physics-shape-cast-all]")
{
    PhysicsSimulation physics;
    REQUIRE(physics.AddBox({.Position = {2, 0, 0}}, {0.5f, 0.5f, 0.5f}, BodyMotion::Static) != BodyHandle{});
    const math::Ray ray{{}, {1, 0, 0}};
    CHECK(physics.SphereCastAll(ray, 0.0f, 6).empty());
    CHECK(physics.CapsuleCastAll(ray, RADIUS, RADIUS, ROTATION, 6).empty());
    CHECK(physics.CapsuleCastAll(ray, RADIUS, HEIGHT, {2, 0, 0, 0}, 6).empty());
    CHECK(physics.BoxCastAll(ray, {0.2f, 0, 0.2f}, ROTATION, 6).empty());
    CHECK(physics.BoxCastAll(ray, {0.2f, 0.2f, 0.2f}, {2, 0, 0, 0}, 6).empty());

    const auto sphere = physics.SphereCastAll(ray, RADIUS, 6);
    const auto capsule = physics.CapsuleCastAll(ray, RADIUS, 2 * RADIUS, ROTATION, 6);
    REQUIRE(sphere.size() == 1);
    REQUIRE(capsule.size() == 1);
    CHECK(capsule[0].Body == sphere[0].Body);
    CHECK(capsule[0].Distance == sphere[0].Distance);
}
