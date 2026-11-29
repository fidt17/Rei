#include "pch.h"
#include "Modules/Physics/PhysicsSimulation.h"
#include "support/PhysicsTestBox.h"
#include "support/NativeEngineFixture.h"
#include "Engine/Services.h"
#include "rei_behaviours/transformation/Transform.h"
#include <limits>

using namespace rei;
using namespace rei::physics;
using namespace rei::tests;
using rei::physics::internal::GetPhysicsSimulation;
using rei::physics::internal::PhysicsSimulation;

TEST_CASE("Physics raycast returns the nearest hit within range for a non-unit direction", "[native][physics-service]")
{
    PhysicsSimulation physics;
    auto farBox = BOX;
    farBox.Transform.Position.x = 4.0f;
    REQUIRE(physics.AddStaticBox(farBox) != BodyHandle{});
    const auto nearBody = physics.AddStaticBox(BOX);
    REQUIRE(nearBody != BodyHandle{});

    const math::Ray ray{{-3.0f, 0.0f, 0.0f}, {17.0f, 0.0f, 0.0f}};
    CHECK_FALSE(physics.Raycast(ray, 2.49f).has_value());
    const auto boundaryHit = physics.Raycast(ray, 2.5f);
    REQUIRE(boundaryHit.has_value());
    CHECK(boundaryHit->Distance == Catch::Approx(2.5f));

    const auto hit = physics.Raycast(ray, 10.0f);
    REQUIRE(hit.has_value());
    CHECK(hit->Body == nearBody);
    CHECK(hit->Entity == ecs::NULL_ENTITY);
    CHECK(hit->Distance == Catch::Approx(2.5f));
    CHECK(hit->Position.x == Catch::Approx(-0.5f));
    CHECK(hit->Position.y == Catch::Approx(0.0f));
    CHECK(hit->Position.z == Catch::Approx(0.0f));

    const auto insideHit = physics.Raycast({{}, ray.Direction}, 10.0f);
    REQUIRE(insideHit.has_value());
    CHECK(insideHit->Body == nearBody);
    CHECK(insideHit->Distance == 0.0f);
    CHECK(insideHit->Normal.Length() == 0.0f);
}

TEST_CASE("Raycast returns the outward world normal of an offset rotated box", "[native][physics-service][physics-raycast]")
{
    PhysicsSimulation physics;
    const BodyTransform transform{.Position = {3, 4, 2}, .Rotation = glm::angleAxis(0.53f, glm::vec3(0, 0, 1))};
    const math::Vector3 center{0.6f, -0.3f, 0.2f};
    const auto body = physics.AddBox(transform, {1.5f, 0.75f, 0.5f}, center, BodyMotion::Static);
    REQUIRE(body != BodyHandle{});

    const auto face = transform.Position + (center + math::Vector3{-1.5f, 0, 0}).Rotate(transform.Rotation);
    const auto expectedNormal = math::Vector3{-1, 0, 0}.Rotate(transform.Rotation);
    const auto tangent = math::Vector3{0, 1, 0}.Rotate(transform.Rotation);
    const auto offset = expectedNormal * 4.0f + tangent;
    const auto hit = physics.Raycast({face + offset, -offset}, 10.0f);
    REQUIRE(hit.has_value());
    CHECK(hit->Body == body);
    CHECK(math::Vector3::Distance(hit->Position, face) < 1e-5f);
    CHECK(math::Vector3::Distance(hit->Normal, expectedNormal) < 1e-5f);
    CHECK(hit->Normal.Length() == Catch::Approx(1.0f));
}

TEST_CASE("Raycast skips Ignore Raycast unless an explicit list names it", "[native][physics-service][physics-raycast]")
{
    PhysicsSimulation physics;
    CHECK_FALSE(physics.ConfigureCollisionLayers(R"({"layers":[{"id":31,"name":"Default"}],"disabled":[]})"));
    REQUIRE(physics.ConfigureCollisionLayers(R"({"layers":[{"id":31,"name":"Target Wall"}],"disabled":[]})"));
    constexpr auto ignoredLayer = CollisionLayerConfiguration::IGNORE_RAYCAST_LAYER;
    constexpr u8 lastLayer = CollisionLayerConfiguration::SLOT_COUNT - 1;

    auto nearBox = BOX;
    nearBox.Layer = ignoredLayer;
    const auto nearBody = physics.AddStaticBox(nearBox);
    auto farBox = BOX;
    farBox.Transform.Position.x = 4.0f;
    farBox.Layer = lastLayer;
    const auto farBody = physics.AddStaticBox(farBox);
    REQUIRE(nearBody != BodyHandle{});
    REQUIRE(farBody != BodyHandle{});

    const math::Ray ray{{-3.0f, 0.0f, 0.0f}, {1.0f, 0.0f, 0.0f}};
    const auto defaultHit = physics.Raycast(ray, 10.0f);
    REQUIRE(defaultHit.has_value());
    CHECK(defaultHit->Body == farBody);
    CHECK_FALSE(physics.Raycast(ray, 4.0f).has_value());

    const auto ignoredHit = physics.Raycast(ray, 10.0f, {"Ignore Raycast", "Target Wall"});
    REQUIRE(ignoredHit.has_value());
    CHECK(ignoredHit->Body == nearBody);
    const auto lastHit = physics.Raycast(ray, 10.0f, {"Missing Layer", "Target Wall"});
    REQUIRE(lastHit.has_value());
    CHECK(lastHit->Body == farBody);
    CHECK_FALSE(physics.Raycast(ray, 10.0f, {}).has_value());
    CHECK_FALSE(physics.Raycast(ray, 10.0f, {""}).has_value());
    CHECK_FALSE(physics.Raycast(ray, 10.0f, {"Missing Layer"}).has_value());
    CHECK_FALSE(physics.Raycast(ray, 10.0f, {"Default"}).has_value());

    REQUIRE(physics.SetBodyLayer(nearBody, 0));
    const auto movedToDefault = physics.Raycast(ray, 10.0f);
    REQUIRE(movedToDefault.has_value());
    CHECK(movedToDefault->Body == nearBody);
    CHECK_FALSE(physics.Raycast(ray, 10.0f, {"Ignore Raycast"}).has_value());
}

TEST_CASE("Physics raycast rejects invalid origins directions and distances", "[native][physics-service]")
{
    PhysicsSimulation physics;
    REQUIRE(physics.AddStaticBox(BOX) != BodyHandle{});
    const math::Ray ray{{-3.0f, 0.0f, 0.0f}, {1.0f, 0.0f, 0.0f}};
    const f32 infinity = std::numeric_limits<f32>::infinity();
    const f32 nan = std::numeric_limits<f32>::quiet_NaN();

    CHECK_FALSE(physics.Raycast({ray.Origin, {}}, 10.0f).has_value());
    CHECK_FALSE(physics.Raycast({ray.Origin, {infinity, 0.0f, 0.0f}}, 10.0f).has_value());
    CHECK_FALSE(physics.Raycast({{nan, 0.0f, 0.0f}, ray.Direction}, 10.0f).has_value());
    CHECK_FALSE(physics.Raycast(ray, 0.0f).has_value());
    CHECK_FALSE(physics.Raycast(ray, -1.0f).has_value());
    CHECK_FALSE(physics.Raycast(ray, infinity).has_value());
}

TEST_CASE("Engine physics raycast follows a static box after movement and removal", "[native][physics-service][engine-integration][isolated]")
{
    Isolated([]
    {
        NativeEngineFixture fixture;
        fixture.Start();
        fixture.OnEngineThread([]
        {
            auto& physics = GetPhysicsSimulation();
            const math::Ray ray{{-3.0f, 0.0f, 0.0f}, {1.0f, 0.0f, 0.0f}};
            CHECK_FALSE(physics.Raycast(ray, 10.0f).has_value());

            const auto body = physics.AddStaticBox(BOX);
            REQUIRE(body != BodyHandle{});
            const auto hit = physics.Raycast(ray, 10.0f);
            REQUIRE(hit.has_value());
            CHECK(hit->Body == body);

            CHECK(physics.SetBodyTransform(body, {.Position = {3.0f, -1.0f, 2.0f}}));
            CHECK_FALSE(physics.Raycast(ray, 10.0f).has_value());

            const math::Ray movedRay{{-3.0f, -1.0f, 2.0f}, ray.Direction};
            const auto movedHit = physics.Raycast(movedRay, 10.0f);
            REQUIRE(movedHit.has_value());
            CHECK(movedHit->Body == body);
            CHECK(movedHit->Distance == Catch::Approx(5.5f));

            REQUIRE(physics.RemoveBody(body));
            CHECK_FALSE(physics.Raycast(movedRay, 10.0f).has_value());
            CHECK_FALSE(physics.SetBodyTransform(body, {}));
        });
        fixture.Stop();
        fixture.Engine.reset();
        CHECK_THROWS(GetPhysicsSimulation());
    }, 15000, 1024);
}
