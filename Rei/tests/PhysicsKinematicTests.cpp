#include "pch.h"
#include "support/NativeEngineFixture.h"
#include "Modules/Physics/PhysicsSimulation.h"
#include "rei_behaviours/physics/PhysicsBody.h"
#include "rei_behaviours/transformation/Transform.h"

#include <algorithm>

using namespace rei;
using namespace rei::physics;
using namespace rei::tests;
using rei::physics::internal::GetPhysicsSimulation;
using rei::physics::internal::PhysicsSimulation;

TEST_CASE("A kinematic target advances across fixed steps and stops once reached", "[native][physics-kinematic]")
{
    constexpr f32 STEP = 0.1f;
    PhysicsSimulation physics;
    const BodyTransform start{};
    const auto platform = physics.AddBox(start, {0.2f, 0.2f, 0.2f}, BodyMotion::Kinematic);
    const auto sensor = physics.AddBody({.Position = {2, 0, 0}}, BoxShape{{0.2f, 0.2f, 0.2f}, {}},
        BodyMotion::Static, {}, 0, {}, true);
    REQUIRE(platform != BodyHandle{});
    REQUIRE(sensor != BodyHandle{});
    CHECK_FALSE(physics.SetKinematicTarget(sensor, start));
    CHECK_FALSE(physics.ApplyImpulse(platform, {0, 10, 0}));

    REQUIRE(physics.SetKinematicTarget(platform, {.Position = {6, 0, 0}}));
    const auto rotation = glm::angleAxis(0.25f, glm::vec3(0, 1, 0));
    REQUIRE(physics.SetKinematicTarget(platform, {.Position = {4, 0, 0}, .Rotation = rotation}));
    CHECK_FALSE(physics.StepFixed(STEP, 0));
    const auto beforeStep = physics.GetBodyTransform(platform);
    REQUIRE(beforeStep);
    CHECK(beforeStep->Position.x == 0);
    REQUIRE(physics.StepFixed(STEP, 4));
    const auto arrived = physics.GetBodyTransform(platform);
    REQUIRE(arrived);
    CHECK(arrived->Position.x == Catch::Approx(4.0f).margin(0.001f));
    CHECK(arrived->Position.y == Catch::Approx(0.0f).margin(0.001f));
    CHECK(std::abs(glm::dot(arrived->Rotation, rotation)) == Catch::Approx(1.0f).margin(0.001f));

    const auto events = physics.DrainColliderEvents();
    REQUIRE(events.size() == 2);
    CHECK(events[0].Kind == ColliderEventKind::Trigger);
    CHECK(events[0].Entered);
    CHECK_FALSE(events[1].Entered);

    REQUIRE(physics.Step(STEP));
    const auto stopped = physics.GetBodyTransform(platform);
    REQUIRE(stopped);
    CHECK(stopped->Position.x == Catch::Approx(4.0f).margin(0.001f));
    CHECK(std::abs(glm::dot(stopped->Rotation, rotation)) == Catch::Approx(1.0f).margin(0.001f));

    REQUIRE(physics.SetKinematicTarget(platform, {.Position = {5, 0, 0}}));
    REQUIRE(physics.SetBodyTransform(platform, start));
    REQUIRE(physics.Step(STEP));
    REQUIRE(physics.GetBodyTransform(platform));
    CHECK(physics.GetBodyTransform(platform)->Position.x == 0);
    REQUIRE(physics.SetKinematicTarget(platform, {.Position = {1, 0, 0}}));
    REQUIRE(physics.RemoveBody(platform));
    CHECK(physics.Step(STEP));
}

TEST_CASE("Friction carries a dynamic body on a kinematic platform", "[native][physics-kinematic]")
{
    PhysicsSimulation physics;
    const PhysicsMaterialProperties grip{.Friction = 1.0f};
    const auto platform = physics.AddBody({}, BoxShape{{2, 0.25f, 1.5f}, {}}, BodyMotion::Kinematic, grip);
    const auto cargo = physics.AddBody({.Position = {0, 0.80f, 0}}, BoxShape{{0.5f, 0.5f, 0.5f}, {}}, BodyMotion::Dynamic, grip);
    REQUIRE(platform != BodyHandle{});
    REQUIRE(cargo != BodyHandle{});

    constexpr f32 STEP = 1.0f / 60.0f;
    REQUIRE(physics.StepFixed(STEP, 24));
    for (i32 frame = 1; frame <= 120; ++frame)
    {
        REQUIRE(physics.SetKinematicTarget(platform, {.Position = {frame * 0.01f, 0, 0}}));
        REQUIRE(physics.Step(STEP));
    }
    const auto carried = physics.GetBodyTransform(cargo);
    REQUIRE(carried);
    CHECK(carried->Position.x == Catch::Approx(1.20f).margin(0.15f));
    CHECK(carried->Position.y == Catch::Approx(0.75f).margin(0.03f));
}

TEST_CASE("A kinematic PhysicsBody follows its authored transform and restores its saved motion when unchecked", "[native][physics-kinematic][engine-integration][isolated]")
{
    Isolated([]
    {
        constexpr i32 BOX = 7312;
        constexpr i32 BODY = 7313;
        constexpr i32 PLATFORM = 1;
        constexpr i32 CARGO = 2;
        const auto vectorFields = [](f32 x, f32 y, f32 z)
        {
            return nlohmann::json{{"x", {{"Value", x}}}, {"y", {{"Value", y}}}, {"z", {{"Value", z}}}};
        };
        NativeEngineFixture engine(rei::internal::engine::PlayMode, "kinematic transform", [&](TemporaryDirectory& files)
        {
            auto settings = SerializedField("_motion", static_cast<i32>(BodyMotion::Static));
            settings.update(SerializedField("_kinematic", true));
            const auto deckTransform = SerializedField("_scale", vectorFields(1, 1, 1));
            auto cargoTransform = deckTransform;
            cargoTransform.update(SerializedField("_position", vectorFields(0, 0.80f, 0)));
            PrepareEngineResources(files, "kinematic transform", nlohmann::json::array({
                SceneObject(PLATFORM, "Platform", nlohmann::json::array({
                    SceneBehaviour(PROBE_TRANSFORM, deckTransform),
                    SceneBehaviour(BOX, SerializedField("_size", vectorFields(5.0f, 0.5f, 3.0f))),
                    SceneBehaviour(BODY, settings)
                })),
                SceneObject(CARGO, "Cargo from an older scene", nlohmann::json::array({
                    SceneBehaviour(PROBE_TRANSFORM, cargoTransform),
                    SceneBehaviour(BOX), SceneBehaviour(BODY)
                }))
            }));
        });
        BodyHandle deckHandle;
        engine.Start();
        engine.WaitForNextFrames(3);
        engine.OnEngineThread([&]
        {
            const auto platform = GetEntityManager().GetBySceneId(PLATFORM);
            const auto cargo = GetEntityManager().GetBySceneId(CARGO);
            ECS_WORLD(GetInternalWorld());
            CHECK(GET(cargo, PhysicsBody).GetMotion() == BodyMotion::Dynamic);
            CHECK(GET(platform, PhysicsBody).GetMotion() == BodyMotion::Kinematic);
            CHECK_FALSE(GET(platform, PhysicsBody).ApplyImpulse({0, 100, 0}));
            CHECK(GetPhysicsSimulation().GetSyncContext().GetDynamicHandle(platform) == BodyHandle{});
            const auto floorHit = GetPhysicsSimulation().Raycast({{0, -2.0f, 0}, {0, 1, 0}}, 3);
            REQUIRE(floorHit);
            REQUIRE(floorHit->Entity == platform);
            deckHandle = floorHit->Body;
            GET(platform, Transform).SetWorldPosition({1.35f, 0, 0});
        });
        std::optional<BodyTransform> nativeDeck;
        const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(2);
        do
        {
            engine.WaitForNextFrames(2);
            engine.OnEngineThread([&] { nativeDeck = GetPhysicsSimulation().GetBodyTransform(deckHandle); });
        } while (nativeDeck && std::abs(nativeDeck->Position.x - 1.35f) > 0.01f && std::chrono::steady_clock::now() < deadline);
        REQUIRE(nativeDeck);
        CHECK(nativeDeck->Position.x == Catch::Approx(1.35f).margin(0.01f));
        engine.OnEngineThread([&]
        {
            auto& manager = GetEntityManager();
            const auto platform = manager.GetBySceneId(PLATFORM);
            ECS_WORLD(GetInternalWorld());
            CHECK(GET(platform, Transform).GetWorldPosition().x == Catch::Approx(1.35f));
            const auto hit = GetPhysicsSimulation().Raycast({{1.35f, -2.0f, 0}, {0, 1, 0}}, 3);
            REQUIRE(hit);
            CHECK(hit->Entity == platform);

            manager.GetBehaviourRegistry().SetBehaviourData(platform, BODY, SerializedField("_kinematic", false));
            CHECK(GET(platform, PhysicsBody).GetMotion() == BodyMotion::Static);
        });
        engine.WaitForNextFrames(3);
        engine.OnEngineThread([&]
        {
            auto& manager = GetEntityManager();
            const auto platform = manager.GetBySceneId(PLATFORM);
            ECS_WORLD(GetInternalWorld());
            const auto saved = manager.GetBehaviourRegistry().GetBehaviourData(platform, BODY);
            CHECK(saved.at("_kinematic") == false);
            CHECK(saved.at("_motion") == static_cast<i32>(BodyMotion::Static));
            CHECK(GetPhysicsSimulation().GetSyncContext().GetDynamicHandle(platform) == BodyHandle{});
        });
        engine.Stop();
    }, 35000, 1536);
}
