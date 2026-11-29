#include "pch.h"
#include "catch_amalgamated.hpp"

#include "Modules/Physics/PhysicsSimulation.h"

using namespace rei;
using namespace rei::physics;
using rei::physics::internal::PhysicsSimulation;

TEST_CASE("Invalid compound edits preserve the previously registered collider", "[native][physics-service][physics-compound]")
{
    PhysicsSimulation physics({.ObjectLayerCount = 32});
    const CompoundChild child{
        BoxShape{{0.4f, 0.4f, 0.4f}}, {2, 0, 0}, {1, 0, 0, 0}, 1, 31
    };
    const auto body = physics.AddBody({}, CompoundShape{{child}}, BodyMotion::Static);
    REQUIRE(body != BodyHandle{});

    auto wrongLayer = child;
    wrongLayer.Layer = 32;
    wrongLayer.Position = {6, 0, 0};
    CHECK(physics.AddBody({}, CompoundShape{{wrongLayer}}, BodyMotion::Static) == BodyHandle{});
    REQUIRE_FALSE(physics.SetBodyShape(body, CompoundShape{{wrongLayer}}));

    auto missingId = child;
    missingId.Id = 0;
    missingId.Position = {6, 0, 0};
    REQUIRE_FALSE(physics.SetBodyShape(body, CompoundShape{{missingId}}));

    auto wrongMaterial = child;
    wrongMaterial.Material = PhysicsMaterialProperties{.Friction = -1};
    CHECK_FALSE(physics.SetBodyShape(body, CompoundShape{{wrongMaterial}}));

    const math::Ray ray{{}, {1, 0, 0}};
    const auto hit = physics.Raycast(ray, 4);
    REQUIRE(hit);
    CHECK(hit->Body == body);
    REQUIRE(physics.SetBodyShape(body, CompoundShape{}));
    CHECK_FALSE(physics.Raycast(ray, 4));
}

TEST_CASE("Compound children retain independent layers in physical queries", "[native][physics-service][physics-compound]")
{
    PhysicsSimulation physics;
    constexpr glm::quat rotation{1, 0, 0, 0};
    const BoxShape box{{0.4f, 0.4f, 0.4f}, {}};
    const CompoundShape shape{{
        {box, {2, 0, 0}, rotation, 1, 2},
        {box, {4, 0, 0}, rotation, 2, 4},
        {box, {6, 0, 0}, rotation, 3}
    }};
    const auto body = physics.AddBody({}, shape, BodyMotion::Static);
    REQUIRE(body != BodyHandle{});
    const ecs::Entity root{10, 1}, hidden{11, 1}, water{12, 1}, normal{13, 1};
    physics.GetSyncContext().RegisterCompound(body, root, {{1, {hidden}}, {2, {water}}, {3, {normal}}});
    const math::Ray ray{{}, {1, 0, 0}};

    const auto closest = physics.Raycast(ray, 8);
    REQUIRE(closest);
    CHECK(closest->Entity == water);
    const auto defaultHits = physics.RaycastAll(ray, 8, {"Default"});
    REQUIRE(defaultHits.size() == 1);
    CHECK(defaultHits[0].Entity == normal);
    const auto ignored = physics.RaycastAll(ray, 8, {"Ignore Raycast"});
    REQUIRE(ignored.size() == 1);
    CHECK(ignored[0].Entity == hidden);
    const auto sphere = physics.SphereCast(ray, 0.1f, 8, {"Default"});
    REQUIRE(sphere);
    CHECK(sphere->Entity == normal);
    const auto capsules = physics.CapsuleCastAll(ray, 0.1f, 0.4f, rotation, 8, {"Water"});
    REQUIRE(capsules.size() == 1);
    CHECK(capsules[0].Entity == water);
    const auto boxes = physics.BoxCastAll(ray, {0.15f, 0.15f, 0.15f}, rotation, 8, {"Default", "Water"});
    REQUIRE(boxes.size() == 2);
    CHECK(boxes[0].Entity == water);
    CHECK(boxes[1].Entity == normal);
    const auto overlap = physics.OverlapBox({4, 0, 0}, {3, 1, 1}, rotation, {"Ignore Raycast"});
    REQUIRE(overlap.size() == 1);
    CHECK(overlap[0].Entity == hidden);

    REQUIRE(physics.SetBodyLayer(body, 4));
    CHECK(physics.RaycastAll(ray, 8, {"Default"}).empty());
    const auto changed = physics.RaycastAll(ray, 8, {"Water"});
    REQUIRE(changed.size() == 2);
    CHECK(changed[1].Entity == normal);
    CHECK(changed[1].Body == body);
}

TEST_CASE("Compound materials and layers change actual contact response", "[native][physics-service][physics-compound]")
{
    PhysicsSimulation physics;
    REQUIRE(physics.ConfigureCollisionLayers(R"({"layers":[],"disabled":[[0,4]]})"));
    constexpr glm::quat rotation{1, 0, 0, 0};
    const BoxShape slab{{2, 0.3f, 2}, {}};
    const CompoundShape floor{{
        {slab, {-5, 0, 0}, rotation, 1, 0, PhysicsMaterialProperties{0, 0}},
        {slab, {0, 0, 0}, rotation, 2, 0, PhysicsMaterialProperties{1, 0.9f}},
        {slab, {5, 0, 0}, rotation, 3, 4, PhysicsMaterialProperties{1, 0.9f}}
    }};
    const auto compound = physics.AddBody({}, floor, BodyMotion::Static);
    REQUIRE(compound != BodyHandle{});
    const auto drop = [&](const f32 x)
    {
        return physics.AddBody({.Position = {x, 2, 0}}, SphereShape{0.2f, {}}, BodyMotion::Dynamic, {1, 0}, 0, 1.f);
    };
    const auto damped = drop(-5);
    const auto elastic = drop(0);
    const auto filtered = drop(5);
    REQUIRE(damped != BodyHandle{});
    REQUIRE(elastic != BodyHandle{});
    REQUIRE(filtered != BodyHandle{});
    REQUIRE(physics.SetBodyVelocity(damped, {.Linear = {0, 0, 2}}));
    REQUIRE(physics.SetBodyVelocity(elastic, {.Linear = {0, 0, 2}}));

    f32 highestDamped = 0;
    f32 highestElastic = 0;
    bool dampedContact = false;
    bool elasticContact = false;
    bool filteredContact = false;
    for (i32 i = 0; i < 45; ++i)
    {
        REQUIRE(physics.Step(1.f / 60));
        const auto a = physics.GetBodyVelocity(damped);
        const auto b = physics.GetBodyVelocity(elastic);
        REQUIRE(a);
        REQUIRE(b);
        highestDamped = (std::max)(highestDamped, a->Linear.y);
        highestElastic = (std::max)(highestElastic, b->Linear.y);
        for (const auto& event : physics.DrainColliderEvents())
        {
            dampedContact |= event.Entered && event.First == compound && event.FirstShape == 1 && event.Second == damped;
            elasticContact |= event.Entered && event.First == compound && event.FirstShape == 2 && event.Second == elastic;
            filteredContact |= event.Entered && event.First == compound && event.Second == filtered;
        }
    }
    CHECK(dampedContact);
    CHECK(elasticContact);
    CHECK_FALSE(filteredContact);
    CHECK(highestDamped < 0.5f);
    CHECK(highestElastic > 2.5f);
    const auto a = physics.GetBodyVelocity(damped);
    const auto b = physics.GetBodyVelocity(elastic);
    REQUIRE(a);
    REQUIRE(b);
    CHECK(a->Linear.z > b->Linear.z + 0.25f);
    const auto passThrough = physics.GetBodyTransform(filtered);
    REQUIRE(passThrough);
    CHECK(passThrough->Position.y < 0.0f);
}

TEST_CASE("Sensors filter the individual layer of each compound child", "[native][physics-service][physics-compound]")
{
    PhysicsSimulation physics({.Gravity = {}});
    REQUIRE(physics.ConfigureCollisionLayers(R"({"layers":[],"disabled":[[0,4]]})"));
    constexpr glm::quat rotation{1, 0, 0, 0};
    const BoxShape box{{0.3f, 0.3f, 0.3f}, {}};
    const auto compound = physics.AddBody({}, CompoundShape{{
        {box, {-0.6f, 0, 0}, rotation, 1, 0},
        {box, {0.6f, 0, 0}, rotation, 2, 4}
    }}, BodyMotion::Static);
    const auto sensor = physics.AddBody({}, SphereShape{1, {}}, BodyMotion::Dynamic, {}, 0, {}, true);
    REQUIRE(compound != BodyHandle{});
    REQUIRE(sensor != BodyHandle{});

    REQUIRE(physics.Step(1.f / 60));
    const auto enters = physics.DrainColliderEvents();
    REQUIRE(enters.size() == 1);
    CHECK(enters[0].Kind == ColliderEventKind::Trigger);
    CHECK(enters[0].Entered);
    CHECK(enters[0].First == compound);
    CHECK(enters[0].FirstShape == 1);
    CHECK(enters[0].Second == sensor);

    REQUIRE(physics.SetBodyTransform(sensor, {.Position = {4, 0, 0}}));
    REQUIRE(physics.Step(1.f / 60));
    const auto exits = physics.DrainColliderEvents();
    REQUIRE(exits.size() == 1);
    CHECK(exits[0].Kind == ColliderEventKind::Trigger);
    CHECK_FALSE(exits[0].Entered);
    CHECK(exits[0].FirstShape == 1);
}
