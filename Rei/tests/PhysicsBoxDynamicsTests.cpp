#include "pch.h"
#include "Modules/Physics/Bodies/StaticBoxSettings.h"
#include "Modules/Physics/PhysicsSimulation.h"
#include "support/PhysicsSceneTestSupport.h"
#include "Engine/Services.h"
#include "rei_behaviours/physics/BoxCollider.h"
#include "rei_behaviours/physics/PhysicsBody.h"
#include "rei_behaviours/transformation/Transform.h"
#include <array>
#include <cmath>

using namespace rei;
using namespace rei::physics;
using namespace rei::tests;
using rei::physics::internal::GetPhysicsSimulation;
using rei::physics::internal::PhysicsSimulation;

TEST_CASE("Dynamic box falls onto a static floor with its local center offset", "[native][physics-service][box-center]")
{
    constexpr f32 STEP_SECONDS = 1.0f / 60.0f;
    const auto boxLayer = GENERATE(u8{0}, u8{1});
    const f32 centerY = GENERATE(0.0f, 0.75f);
    PhysicsSimulation physics({.MaxBodies = 16, .ObjectLayerCount = 2});
    const auto floor = physics.AddStaticBox({.Transform = {.Position = {0.0f, -0.5f, 0.0f}}, .HalfExtents = {5.0f, 0.5f, 5.0f}});
    REQUIRE(floor != BodyHandle{});

    const BodyTransform start{.Position = {0.0f, 4.0f, 0.0f}, .Rotation = glm::angleAxis(0.4f, glm::vec3(0.0f, 1.0f, 0.0f))};
    const auto body = physics.AddBox(start, {0.5f, 0.5f, 0.5f}, {0, centerY, 0}, BodyMotion::Dynamic, boxLayer);
    REQUIRE(body != BodyHandle{});
    REQUIRE_FALSE(physics.GetBodyTransform({}).has_value());
    const auto initial = physics.GetBodyTransform(body);
    REQUIRE(initial.has_value());
    CHECK(initial->Position.y == Catch::Approx(4.0f));
    CHECK(std::abs(glm::dot(initial->Rotation, start.Rotation)) == Catch::Approx(1.0f));

    for (i32 step = 0; step < 180; ++step)
    {
        REQUIRE(physics.Step(STEP_SECONDS));
        if (step != 14) continue;
        const auto falling = physics.GetBodyTransform(body);
        REQUIRE(falling.has_value());
        CHECK(falling->Position.y < 3.9f);
        CHECK(falling->Position.y > 1.0f);
    }

    const auto landed = physics.GetBodyTransform(body);
    REQUIRE(landed.has_value());
    CHECK(landed->Position.y == Catch::Approx(0.5f - centerY).margin(0.025f));
    for (i32 step = 0; step < 30; ++step) REQUIRE(physics.Step(STEP_SECONDS));

    const auto settled = physics.GetBodyTransform(body);
    REQUIRE(settled.has_value());
    CHECK(settled->Position.y == Catch::Approx(landed->Position.y).margin(0.005f));
    const auto floorTransform = physics.GetBodyTransform(floor);
    REQUIRE(floorTransform.has_value());
    CHECK(floorTransform->Position.y == Catch::Approx(-0.5f));

    const auto hit = physics.Raycast({{0.0f, 2.0f, 0.0f}, {0.0f, -1.0f, 0.0f}}, 3.0f);
    REQUIRE(hit.has_value());
    CHECK(hit->Body == body);
    CHECK(hit->Position.y == Catch::Approx(1.0f).margin(0.025f));

    REQUIRE(physics.SetBodyTransform(body, start));
    for (i32 step = 0; step < 15; ++step) REQUIRE(physics.Step(STEP_SECONDS));
    const auto fallingAgain = physics.GetBodyTransform(body);
    REQUIRE(fallingAgain.has_value());
    CHECK(fallingAgain->Position.y < 3.9f);

    REQUIRE(physics.SetBoxHalfExtents(body, {0.5f, 0.75f, 0.5f}));
    for (i32 step = 0; step < 180; ++step) REQUIRE(physics.Step(STEP_SECONDS));
    const auto resized = physics.GetBodyTransform(body);
    REQUIRE(resized.has_value());
    CHECK(resized->Position.y == Catch::Approx(0.75f - centerY).margin(0.025f));

    REQUIRE(physics.RemoveBody(body));
    CHECK_FALSE(physics.GetBodyTransform(body).has_value());
}

TEST_CASE("PhysicsBody mass controls collisions and survives a collider resize", "[native][physics-service][physics-mass][engine-integration][isolated]")
{
    Isolated([]
    {
        constexpr std::array<f32, 4> X = {-9.0f, -3.0f, 3.0f, 9.0f};
        constexpr f32 HEAVY_MASS = 20.0f;
        NativeEngineFixture fixture(rei::internal::engine::EditorMode, "physics-mass", [&](TemporaryDirectory& files)
        {
            auto entities = nlohmann::json::array();
            for (size_t i = 0; i < X.size(); ++i)
            {
                auto transform = SerializedField("_position", VectorFields(X[i], 0, 0));
                transform.update(SerializedField("_scale", VectorFields(1, 1, 1)));
                auto body = SerializedField("_motion", static_cast<i32>(BodyMotion::Static));
                if (i == 1) body.update(SerializedField("_mass", HEAVY_MASS));
                entities.push_back(SceneObject(static_cast<i32>(i + 1), "Target", nlohmann::json::array({
                    SceneBehaviour(PROBE_TRANSFORM, transform), SceneBehaviour(BOX_COLLIDER_ID), SceneBehaviour(PHYSICS_BODY_ID, body)
                })));
            }
            PrepareEngineResources(files, "physics-mass", entities);
        });
        fixture.Start();

        const auto targetAt = [](const f32 x)
        {
            const auto hit = GetPhysicsSimulation().Raycast({{x, 4, 0}, {0, -1, 0}}, 6.0f);
            REQUIRE(hit.has_value());
            return hit->Body;
        };
        std::array<BodyHandle, X.size()> targets;
        std::array<BodyHandle, X.size()> strikers;

        fixture.WaitForNextFrames(2);
        fixture.OnEngineThread([&]
        {
            auto& physics = GetPhysicsSimulation();
            CHECK_FALSE(physics.SetBodyMass(targetAt(X[0]), HEAVY_MASS));
            for (size_t i = 0; i < X.size(); ++i)
            {
                strikers[i] = physics.AddBox({.Position = {X[i], 50, 0}}, {0.5f, 0.5f, 0.5f}, {}, BodyMotion::Dynamic,
                    {.Friction = 0.0f, .Bounciness = 1.0f}, 0, 1.0f);
                REQUIRE(strikers[i] != BodyHandle{});
            }
            for (i32 step = 0; step < 60; ++step) REQUIRE(physics.Step(1.0f / 60.0f));

            auto& manager = GetEntityManager();
            auto& behaviours = manager.GetBehaviourRegistry();
            const auto bodyId = behaviours.GetId<PhysicsBody>();
            const auto light = manager.GetBySceneId(1);
            CHECK(behaviours.GetBehaviourData(light, bodyId).at("_mass") == 1.0f);
            behaviours.SetBehaviourData(light, bodyId, SerializedField("_mass", 0.0f));
            CHECK(behaviours.GetBehaviourData(light, bodyId).at("_mass") == 1.0f);
            for (size_t i = 0; i < X.size(); ++i)
            {
                behaviours.SetBehaviourData(manager.GetBySceneId(static_cast<i32>(i + 1)), bodyId,
                    SerializedField("_motion", static_cast<i32>(BodyMotion::Dynamic)));
            }
        });

        fixture.WaitForNextFrames(2);
        fixture.OnEngineThread([&]
        {
            for (size_t i = 0; i < X.size(); ++i) targets[i] = targetAt(X[i]);

            auto& manager = GetEntityManager();
            auto& behaviours = manager.GetBehaviourRegistry();
            for (const i32 sceneId : {3, 4})
            {
                const auto entity = manager.GetBySceneId(sceneId);
                behaviours.SetBehaviourData(entity, behaviours.GetId<PhysicsBody>(), SerializedField("_mass", HEAVY_MASS));
            }
        });

        fixture.WaitForNextFrames(2);
        fixture.OnEngineThread([]
        {
            auto& manager = GetEntityManager();
            auto& behaviours = manager.GetBehaviourRegistry();
            behaviours.SetBehaviourData(manager.GetBySceneId(4), behaviours.GetId<BoxCollider>(), SerializedField("_size", VectorFields(2, 1, 1)));
        });

        fixture.WaitForNextFrames(2);
        fixture.OnEngineThread([&]
        {
            auto& physics = GetPhysicsSimulation();
            CHECK(targetAt(X.back() + 0.75f) == targets.back());
            for (size_t i = 0; i < X.size(); ++i)
            {
                CHECK(targetAt(X[i]) == targets[i]);
                REQUIRE(physics.SetBodyTransform(strikers[i], {.Position = {X[i], 1.08f, 0}}));
            }
            for (i32 step = 0; step < 12; ++step) REQUIRE(physics.Step(1.0f / 120.0f));

            std::array<f32, X.size()> heights;
            for (size_t i = 0; i < X.size(); ++i)
            {
                const auto pose = physics.GetBodyTransform(targets[i]);
                REQUIRE(pose.has_value());
                heights[i] = pose->Position.y;
            }
            CAPTURE(heights);
            CHECK(heights[1] - heights[0] > 0.4f);
            CHECK(heights[2] == Catch::Approx(heights[1]).margin(0.035f));
            CHECK(heights[3] == Catch::Approx(heights[1]).margin(0.035f));
        });
        fixture.Stop();
    }, 35000, 1536);
}
