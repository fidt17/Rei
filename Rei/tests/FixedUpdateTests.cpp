#include "pch.h"
#include "support/NativeEngineFixture.h"

#include "Modules/Components/ActiveTag.h"
#include "Modules/Physics/PhysicsService.h"
#include "Modules/Physics/Systems/PhysicsStepSystem.h"

using namespace rei;
using namespace rei::physics;
using namespace rei::tests;

TEST_CASE("FixedUpdate applies the same force at different frame rates", "[native][physics-step][isolated]")
{
    Isolated([]
    {
        BehaviourFixture fixture;
        const auto active = fixture.Entity(1);
        const auto inactive = fixture.Entity(2);
        ECS_WORLD(fixture.World);
        DISABLE(inactive);
        fixture.Add(active, PROBE_A);
        fixture.Add(active, PROBE_B).Disable();
        fixture.Add(inactive, PROBE_C);
        fixture.StartStage();
        fixture.DeleteStartEvents();
        fixture.Add(active, PROBE_D);

        const auto simulate = [&](const i32 frameRate)
        {
            PhysicsService physics({.Gravity = {}});
            PhysicsStepSystem system(fixture.World);
            const auto body = physics.AddBody({}, BoxShape{{0.5f, 0.5f, 0.5f}}, BodyMotion::Dynamic, {}, 0, 1.0f);
            REQUIRE(body != BodyHandle{});
            std::vector<f32> speedsBeforeStep;
            fixture.Events->FixedAction = [&](const i32 id, const ecs::Entity entity, const f32 stepSeconds)
            {
                REQUIRE(id == PROBE_A);
                CHECK(entity == active);
                CHECK(stepSeconds == Catch::Approx(1.0f / 60.0f));
                speedsBeforeStep.push_back(physics.GetBodyVelocity(body)->Linear.x);
                REQUIRE(physics.ApplyForce(body, {6, 0, 0}, stepSeconds));
            };

            for (i32 frame = 0; frame < frameRate; ++frame) system.Advance(physics, 1.0 / frameRate);
            fixture.Events->FixedAction = {};
            REQUIRE(speedsBeforeStep.size() == 60);
            CHECK(speedsBeforeStep.front() == 0);
            const auto speed = physics.GetBodyVelocity(body)->Linear.x;
            CHECK(speed > speedsBeforeStep.back());
            CHECK(speed == Catch::Approx(6.0f).margin(0.2f));
            return speed;
        };
        const auto speedAt30Fps = simulate(30);
        const auto speedAt120Fps = simulate(120);
        CHECK(speedAt30Fps == Catch::Approx(speedAt120Fps).margin(0.0001f));
    });
}

TEST_CASE("Play runs FixedUpdate after Start and editor mode skips it", "[native][physics-step][engine-integration][isolated]")
{
    Isolated([]
    {
        using namespace rei::internal::engine;
        const auto mode = GENERATE(PlayMode, EditorMode);
        NativeEngineFixture fixture(mode, "fixed-update", [](TemporaryDirectory& files)
        {
            PrepareEngineResources(files, "fixed-update", nlohmann::json::array({
                SceneObject(1, "Fixed update probe", nlohmann::json::array({
                    SceneBehaviour(PROBE_TRANSFORM), SceneBehaviour(PROBE_A)
                }))
            }));
        });
        i32 fixedCalls = 0;
        fixture.Resources.Events->FixedAction = [&](const i32 id, const ecs::Entity, const f32 stepSeconds)
        {
            CHECK(id == PROBE_A);
            CHECK(stepSeconds == Catch::Approx(1.0f / 60.0f));
            REQUIRE(fixture.Resources.Count(PROBE_A, "Start") == 1);
            ++fixedCalls;
        };

        fixture.Start();
        i32 callsBeforeCatchUp = 0;
        fixture.OnEngineThread([&]
        {
            callsBeforeCatchUp = fixedCalls;
            std::this_thread::sleep_for(std::chrono::milliseconds(100));
        });
        fixture.WaitForNextFrames(3);
        fixture.OnEngineThread([&]
        {
            if (mode == PlayMode) CHECK(fixedCalls - callsBeforeCatchUp >= 4);
            else CHECK(fixedCalls == 0);
        });
        fixture.Stop();
    }, 35000, 1536);
}
