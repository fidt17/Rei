#include "pch.h"
#include "support/NativeEngineFixture.h"

#include "Common/Profiling/ProfileMarkers.h"
#include "Modules/Components/ActiveTag.h"
#include "Modules/Physics/PhysicsSimulation.h"
#include "Modules/Physics/Systems/PhysicsStepSystem.h"

using namespace rei;
using namespace rei::physics;
using namespace rei::tests;
using rei::physics::internal::PhysicsSimulation;

TEST_CASE("Update and FixedUpdate skip default callbacks and respect live handlers", "[native][physics-step][isolated]")
{
    Isolated([]
    {
        BehaviourFixture fixture;
        const auto entity = fixture.Entity(1);
        fixture.Registry->Del<Transform>(entity);
        fixture.Add(entity, PROBE_TRANSFORM);
        fixture.Add(entity, PROBE_A);
        fixture.Add(entity, PROBE_B);
        fixture.StartStage();
        fixture.DeleteStartEvents();

        PhysicsSimulation physics;
        PhysicsStepSystem system(fixture.World);
        profiling::ProfilingService profiler;
        REQUIRE(profiler.Register(profiling::markers::ALL));
        REQUIRE(std::string_view(profiler.RequestCapture(1).Status) == "queued");
        profiler.BeginFrame();

        fixture.UpdateStage();
        CHECK(fixture.Count(PROBE_A, "Update") == 1);
        CHECK(fixture.Count(PROBE_B, "Update") == 1);

        std::vector<i32> called;
        bool removeNextHandler = false;
        fixture.Events->FixedAction = [&](const i32 id, const ecs::Entity, const f32)
        {
            called.push_back(id);
            if (id == PROBE_A && removeNextHandler)
                fixture.Manager->GetBehaviourRegistry().DeleteBehaviour(entity, PROBE_B);
        };
        system.Advance(physics, 1.0 / 60);
        removeNextHandler = true;
        system.Advance(physics, 1.0 / 60);
        removeNextHandler = false;
        fixture.Add(entity, PROBE_B);
        system.Advance(physics, 1.0 / 60);
        fixture.StartStage();
        fixture.DeleteStartEvents();
        system.Advance(physics, 1.0 / 60);
        fixture.Events->FixedAction = {};

        profiler.EndFrame();
        profiler.BeginFrame();
        const auto snapshot = profiler.CopySnapshot(profiling::SnapshotView::LastCapture);
        REQUIRE(snapshot.InvalidFrames == 0);
        const auto metrics = std::span(snapshot.Metrics).first(snapshot.MetricCount);
        const auto calls = [&](const u64 id)
        {
            const auto metric = std::ranges::find(metrics, id, &profiling::Metric::Id);
            REQUIRE(metric != metrics.end());
            return metric->Calls;
        };
        const std::vector expected{PROBE_A, PROBE_B, PROBE_A, PROBE_A, PROBE_A, PROBE_B};
        CHECK(called == expected);
        CHECK(calls(profiling::markers::BEHAVIOUR_CALLBACK.Id) == 2);
        CHECK(calls(profiling::markers::FIXED_BEHAVIOUR_CALLBACK.Id) == expected.size());
    });
}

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
            PhysicsSimulation physics({.Gravity = {}});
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
