#include "pch.h"
#include "support/NativeEngineFixture.h"

#include <limits>

#include "Engine/Services.h"
#include "Modules/Physics/Bodies/StaticBoxSettings.h"
#include "Modules/Physics/PhysicsService.h"

namespace
{
    using namespace rei;
    using namespace rei::physics;
    using namespace rei::tests;

    const StaticBoxSettings BOX{.HalfExtents = {0.5f, 1.0f, 1.5f}};
}

TEST_CASE("Physics service validates box geometry and reuses capacity without reusing handles", "[native][physics-service]")
{
    PhysicsService physics(PhysicsSettings{.MaxBodies = 1, .ObjectLayerCount = 1});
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

    const auto original = physics.AddStaticBox(BOX);
    REQUIRE(original != BodyHandle{});
    CHECK(physics.AddStaticBox(BOX) == BodyHandle{});

    BodyTransform transform;
    transform.Rotation = {0.0f, 0.0f, 0.0f, 0.0f};
    CHECK_FALSE(physics.SetBodyTransform(original, transform));
    REQUIRE(physics.RemoveBody(original));

    const auto replacement = physics.AddStaticBox(BOX);
    REQUIRE(replacement != BodyHandle{});
    CHECK(replacement != original);
    CHECK_FALSE(physics.SetBodyTransform(original, {}));
    CHECK_FALSE(physics.RemoveBody(original));
    CHECK(physics.RemoveBody(replacement));
}

TEST_CASE("Physics raycast returns the nearest hit within range for a non-unit direction", "[native][physics-service]")
{
    PhysicsService physics;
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
    CHECK(hit->Distance == Catch::Approx(2.5f));
    CHECK(hit->Position.x == Catch::Approx(-0.5f));
    CHECK(hit->Position.y == Catch::Approx(0.0f));
    CHECK(hit->Position.z == Catch::Approx(0.0f));

    const auto insideHit = physics.Raycast({{}, ray.Direction}, 10.0f);
    REQUIRE(insideHit.has_value());
    CHECK(insideHit->Body == nearBody);
    CHECK(insideHit->Distance == 0.0f);
}

TEST_CASE("Physics raycast rejects invalid origins directions and distances", "[native][physics-service]")
{
    PhysicsService physics;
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
            auto& physics = GetPhysics();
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
        CHECK_THROWS(GetPhysics());
    }, 15000, 1024);
}
