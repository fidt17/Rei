#include "pch.h"
#include "Modules/Physics/PhysicsSimulation.h"
#include "support/PhysicsTestBox.h"
#include "support/PhysicsSceneTestSupport.h"
#include "Common/Profiling/ProfileMarkers.h"
#include "Engine/Services.h"
#include "Modules/Physics/Systems/PhysicsStepSystem.h"
#include <array>
#include <chrono>
#include <limits>
#include <thread>

using namespace rei;
using namespace rei::physics;
using namespace rei::tests;
using rei::physics::internal::GetPhysicsSimulation;
using rei::physics::internal::PhysicsSimulation;

namespace
{
    u64 PhysicsStepCalls(const profiling::Snapshot& snapshot)
    {
        for (u32 index = 0; index < snapshot.MetricCount; ++index)
            if (snapshot.Metrics[index].Id == profiling::markers::PHYSICS_STEP.Id) return snapshot.Metrics[index].Calls;
        throw std::runtime_error("Physics step profiler metric is missing");
    }
}

TEST_CASE("Physics step rejects invalid durations and accepts a static scene", "[native][physics-service][physics-step]")
{
    PhysicsSimulation physics;
    REQUIRE(physics.AddStaticBox(BOX) != BodyHandle{});
    CHECK_FALSE(physics.Step(0.0f));
    CHECK_FALSE(physics.Step(-1.0f));
    CHECK_FALSE(physics.Step(std::numeric_limits<f32>::infinity()));
    CHECK_FALSE(physics.Step(std::numeric_limits<f32>::quiet_NaN()));
    REQUIRE(physics.Step(1.0f / 60.0f));
    CHECK(physics.Raycast({{-3.0f, 0.0f, 0.0f}, {1.0f, 0.0f, 0.0f}}, 10.0f).has_value());
}

TEST_CASE("Physics loop accumulates frame time and limits catch-up work", "[native][physics-step]")
{
    PhysicsSimulation physics;
    PhysicsStepSystem system(std::make_shared<ecs::World>());
    profiling::ProfilingService profiler;
    REQUIRE(profiler.Register(profiling::markers::ALL));

    const auto stepsInFrame = [&](const f64 deltaSeconds)
    {
        const auto capture = profiler.RequestCapture(1);
        REQUIRE(std::string_view(capture.Status) == "queued");
        profiler.BeginFrame();
        const auto ms = system.Advance(physics, deltaSeconds);
        profiler.EndFrame();
        profiler.BeginFrame();
        profiler.EndFrame();
        const auto snapshot = profiler.CopySnapshot(profiling::SnapshotView::LastCapture);
        REQUIRE(snapshot.State == profiling::CaptureState::Complete);
        REQUIRE(snapshot.InvalidFrames == 0);
        const auto steps = PhysicsStepCalls(snapshot);
        if (steps == 0) CHECK(ms == 0.0f);
        return steps;
    };

    CHECK(stepsInFrame(1.0 / 120.0) == 0);
    CHECK(stepsInFrame(1.0 / 120.0) == 1);
    CHECK(stepsInFrame(1.0 / 30.0) == 2);
    CHECK(stepsInFrame(0.125) == 4);
    CHECK(stepsInFrame(0.0) == 0);
    CHECK(stepsInFrame(1.0 / 120.0) == 1);
}

TEST_CASE("Project physics settings drive gravity and fixed steps", "[native][physics-service][physics-step]")
{
    PhysicsSimulation physics;
    REQUIRE(physics.Configure({.MaxBodies = 8, .Gravity = {0, -30, 0}, .StepsPerSecond = 30, .MaxStepsPerFrame = 1}, ""));
    CHECK_FALSE(physics.Configure({.StepsPerSecond = 0}, ""));
    CHECK(physics.GetSettings().MaxBodies == 8);

    const auto body = physics.AddBox({}, {1, 1, 1}, BodyMotion::Dynamic);
    REQUIRE(body != BodyHandle{});
    PhysicsStepSystem system(std::make_shared<ecs::World>());
    system.Advance(physics, 1.0 / 60.0);
    CHECK(physics.GetBodyVelocity(body)->Linear.y == 0.0f);
    system.Advance(physics, 1.0 / 60.0);
    CHECK(physics.GetBodyVelocity(body)->Linear.y == Catch::Approx(-1.0f).margin(0.02f));
    system.Advance(physics, 0.5);
    CHECK(physics.GetBodyVelocity(body)->Linear.y == Catch::Approx(-2.0f).margin(0.02f));
    CHECK_FALSE(physics.Configure({}, ""));
}

TEST_CASE("Engine steps physics in Play and keeps collider queries in the editor", "[native][physics-step][engine-integration][isolated]")
{
    Isolated([]
    {
        using namespace rei::internal::engine;
        const auto mode = GENERATE(PlayMode, EditorMode);
        NativeEngineFixture fixture(mode, "physics-step", PrepareBoxScene);
        fixture.Start();
        fixture.WaitForNextFrames(2);
        u64 captureId = 0;
        fixture.OnEngineThread([&]
        {
            const auto capture = GetProfiler().RequestCapture(1);
            REQUIRE(std::string_view(capture.Status) == "queued");
            captureId = capture.CaptureId;
            std::this_thread::sleep_for(std::chrono::milliseconds(100));
        });
        fixture.WaitForNextFrames(3);

        const auto snapshot = GetProfiler().CopySnapshot(profiling::SnapshotView::LastCapture);
        REQUIRE(snapshot.CaptureId == captureId);
        REQUIRE(snapshot.State == profiling::CaptureState::Complete);
        REQUIRE(snapshot.InvalidFrames == 0);
        CHECK(PhysicsStepCalls(snapshot) == (mode == PlayMode ? 4 : 0));

        fixture.OnEngineThread([]
        {
            const auto entity = GetEntityManager().GetBySceneId(8);
            REQUIRE(entity != ecs::NULL_ENTITY);
            const auto hit = GetPhysicsSimulation().Raycast({{}, {1, 0, 0}}, 12.0f);
            REQUIRE(hit.has_value());
            CHECK(hit->Distance == Catch::Approx(4.0f));
            CHECK(hit->Entity == entity);
            const auto namedHit = GetPhysicsSimulation().Raycast({{}, {1, 0, 0}}, 12.0f, {"Default"});
            REQUIRE(namedHit.has_value());
            CHECK(namedHit->Entity == entity);
            ECS_WORLD(GetInternalWorld());
            DESTROY_ENTITY(entity);
        });
        fixture.WaitForNextFrames(2);
        fixture.OnEngineThread([]
        {
            CHECK_FALSE(GetPhysicsSimulation().Raycast({{}, {1, 0, 0}}, 12.0f).has_value());
        });
        fixture.Stop();
    }, 35000, 1536);
}
