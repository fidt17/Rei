#include "pch.h"
#include "support/NativeEngineFixture.h"

#include <limits>

#include "Engine/Services.h"
#include "Modules/Physics/Bodies/StaticBoxSettings.h"
#include "Modules/Physics/PhysicsService.h"
#include "Modules/Scenes/SceneManager.h"
#include "rei_behaviours/physics/BoxCollider.h"
#include "rei_behaviours/transformation/Transform.h"

namespace
{
    using namespace rei;
    using namespace rei::physics;
    using namespace rei::tests;

    const StaticBoxSettings BOX{.HalfExtents = {0.5f, 1.0f, 1.5f}};
    constexpr i32 BOX_COLLIDER_ID = 7312;

    nlohmann::json VectorFields(const f32 x, const f32 y, const f32 z)
    {
        return {{"x", {{"Value", x}}}, {"y", {{"Value", y}}}, {"z", {{"Value", z}}}};
    }

    void PrepareBoxScene(TemporaryDirectory& files)
    {
        auto parent = SerializedField("_position", VectorFields(4, 0, 0));
        parent.update(SerializedField("_scale", VectorFields(2, 1, 1)));
        auto child = SerializedField("_parent", 7);
        child.update(SerializedField("_position", VectorFields(1, 0, 0)));
        child.update(SerializedField("_scale", VectorFields(1, 1, 1)));
        PrepareEngineResources(files, "box-collider", nlohmann::json::array({
            SceneObject(7, "Parent", nlohmann::json::array({SceneBehaviour(PROBE_TRANSFORM, parent)})),
            SceneObject(8, "Box", nlohmann::json::array({
                SceneBehaviour(PROBE_TRANSFORM, child),
                SceneBehaviour(BOX_COLLIDER_ID, SerializedField("_size", VectorFields(2, 2, 2)))
            }))
        }));
    }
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
    CHECK_FALSE(physics.SetBoxHalfExtents(original, {0.0f, 1.0f, 1.0f}));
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

TEST_CASE("Scene box colliders sync changed poses and shapes and disappear on unload", "[native][physics-service][engine-integration][isolated]")
{
    Isolated([]
    {
        using namespace rei::internal::engine;
        NativeEngineFixture fixture(GENERATE(PlayMode, EditorMode), "box-collider", PrepareBoxScene);
        fixture.Start();
        fixture.WaitForNextFrames(2);

        const math::Ray ray{{}, {1, 0, 0}};
        BodyHandle initialBody;
        fixture.OnEngineThread([&]
        {
            const auto hit = GetPhysics().Raycast(ray, 12.0f);
            REQUIRE(hit.has_value());
            CHECK(hit->Distance == Catch::Approx(4.0f));
            initialBody = hit->Body;

            const auto parent = GetEntityManager().GetBySceneId(7);
            GetInternalWorld()->GetRegistry()->Get<Transform>(parent).SetLocalPosition({8, 0, 0});
        });

        fixture.WaitForNextFrames(2);
        fixture.OnEngineThread([&]
        {
            CHECK_FALSE(GetPhysics().Raycast(ray, 6.0f).has_value());
            const auto hit = GetPhysics().Raycast(ray, 12.0f);
            REQUIRE(hit.has_value());
            CHECK(hit->Distance == Catch::Approx(8.0f));
            CHECK(hit->Body == initialBody);

            const auto child = GetEntityManager().GetBySceneId(8);
            GetEntityManager().GetBehaviourRegistry().SetBehaviourData(child, BOX_COLLIDER_ID,
                SerializedField("_size", VectorFields(4, 2, 2)));
        });

        fixture.WaitForNextFrames(2);
        fixture.OnEngineThread([&]
        {
            const auto hit = GetPhysics().Raycast(ray, 12.0f);
            REQUIRE(hit.has_value());
            CHECK(hit->Distance == Catch::Approx(6.0f));
            CHECK(hit->Body == initialBody);

            const auto parent = GetEntityManager().GetBySceneId(7);
            GetInternalWorld()->GetRegistry()->DestroyEntity(parent);
        });

        fixture.WaitForNextFrames(2);
        fixture.OnEngineThread([&]
        {
            const auto hit = GetPhysics().Raycast(ray, 12.0f);
            REQUIRE(hit.has_value());
            CHECK(hit->Distance == Catch::Approx(0.0f));
            GetSceneManager().UnloadCurrentScene();
        });

        fixture.WaitForNextFrames(2);
        fixture.OnEngineThread([&] { CHECK_FALSE(GetPhysics().Raycast(ray, 12.0f).has_value()); });
        fixture.Stop();
    }, 35000, 1536);
}
