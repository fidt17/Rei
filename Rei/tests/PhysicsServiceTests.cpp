#include "pch.h"
#include "support/NativeRenderPipelineFixture.h"

#include <chrono>
#include <cmath>
#include <fstream>
#include <limits>
#include <thread>

#include "Common/Profiling/ProfileMarkers.h"
#include "Api/EditorApi.h"
#include "Api/ViewportInputApi.h"
#include "Engine/Services.h"
#include "Modules/Editor/Actions/EditorActionStore.h"
#include "Modules/Editor/Components/SelectedTag.h"
#include "Modules/Editor/TransformationControls/TransformationControl.h"
#include "Modules/Render/Mesh/VertexObjects/CubeVertexObject.h"
#include "Modules/Physics/Bodies/StaticBoxSettings.h"
#include "Modules/Physics/PhysicsService.h"
#include "Modules/Physics/Systems/PhysicsStepSystem.h"
#include "Modules/Scenes/SceneManager.h"
#include "rei_behaviours/physics/BoxCollider.h"
#include "rei_behaviours/physics/CapsuleCollider.h"
#include "rei_behaviours/physics/PhysicsBody.h"
#include "rei_behaviours/physics/SphereCollider.h"
#include "rei_behaviours/transformation/Transform.h"

namespace
{
    using namespace rei;
    using namespace rei::physics;
    using namespace rei::tests;

    const StaticBoxSettings BOX{.HalfExtents = {0.5f, 1.0f, 1.5f}};
    constexpr i32 BOX_COLLIDER_ID = 7312;
    constexpr i32 SPHERE_COLLIDER_ID = 7314;
    constexpr i32 CAPSULE_COLLIDER_ID = 7315;
    constexpr i32 PHYSICS_BODY_ID = 7313;

    void SaveCapture(const char* name, const CapturedFrame& frame)
    {
        std::array<wchar_t, 32768> directory{};
        const auto size = GetEnvironmentVariableW(L"REI_NATIVE_TEST_RUN_DIR", directory.data(), static_cast<DWORD>(directory.size()));
        if (size == 0 || size >= directory.size()) return;

        std::ofstream output(std::filesystem::path(directory.data()) / name, std::ios::binary);
        output << "P6\n" << frame.Width << ' ' << frame.Height << "\n255\n";
        for (size_t i = 0; i < frame.Pixels.size(); i += 4)
            output.write(reinterpret_cast<const char*>(frame.Pixels.data() + i), 3);
        REQUIRE(output.good());
    }

    u64 PhysicsStepCalls(const profiling::Snapshot& snapshot)
    {
        for (u32 index = 0; index < snapshot.MetricCount; ++index)
            if (snapshot.Metrics[index].Id == profiling::markers::PHYSICS_STEP.Id) return snapshot.Metrics[index].Calls;
        throw std::runtime_error("Physics step profiler metric is missing");
    }

    nlohmann::json VectorFields(const f32 x, const f32 y, const f32 z)
    {
        return {{"x", {{"Value", x}}}, {"y", {{"Value", y}}}, {"z", {{"Value", z}}}};
    }

    void PrepareDynamicHierarchy(TemporaryDirectory& files)
    {
        auto parent = SerializedField("_position", VectorFields(0, 30, 0));
        parent.update(SerializedField("_scale", VectorFields(2, 2, 2)));
        auto dynamicChild = SerializedField("_parent", 21);
        dynamicChild.update(SerializedField("_position", VectorFields(3, 0, 0)));
        dynamicChild.update(SerializedField("_scale", VectorFields(1, 1.25f, 1)));
        auto staticChild = SerializedField("_parent", 21);
        staticChild.update(SerializedField("_position", VectorFields(-3, 0, 0)));
        staticChild.update(SerializedField("_scale", VectorFields(1, 1, 1)));

        PrepareEngineResources(files, "dynamic-hierarchy", nlohmann::json::array({
            SceneObject(22, "Dynamic child", nlohmann::json::array({
                SceneBehaviour(PROBE_TRANSFORM, dynamicChild),
                SceneBehaviour(BOX_COLLIDER_ID, SerializedField("_center", VectorFields(0.8f, 0, 0))),
                SceneBehaviour(PHYSICS_BODY_ID)
            })),
            SceneObject(21, "Dynamic parent", nlohmann::json::array({
                SceneBehaviour(PROBE_TRANSFORM, parent), SceneBehaviour(BOX_COLLIDER_ID), SceneBehaviour(PHYSICS_BODY_ID)
            })),
            SceneObject(23, "Static child", nlohmann::json::array({
                SceneBehaviour(PROBE_TRANSFORM, staticChild), SceneBehaviour(BOX_COLLIDER_ID),
                SceneBehaviour(PHYSICS_BODY_ID, SerializedField("_motion", static_cast<i32>(BodyMotion::Static)))
            }))
        }));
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

TEST_CASE("Physics step rejects invalid durations and accepts a static scene", "[native][physics-service][physics-step]")
{
    PhysicsService physics;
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
    PhysicsService physics;
    PhysicsStepSystem system(std::make_shared<ecs::World>());
    profiling::ProfilingService profiler;
    REQUIRE(profiler.Register(std::array{profiling::markers::PHYSICS_STEP}));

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
    PhysicsService physics;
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
            const auto hit = GetPhysics().Raycast({{}, {1, 0, 0}}, 12.0f);
            REQUIRE(hit.has_value());
            CHECK(hit->Distance == Catch::Approx(4.0f));
            CHECK(hit->Entity == entity);
            const auto namedHit = GetPhysics().Raycast({{}, {1, 0, 0}}, 12.0f, {"Default"});
            REQUIRE(namedHit.has_value());
            CHECK(namedHit->Entity == entity);
            ECS_WORLD(GetInternalWorld());
            DESTROY_ENTITY(entity);
        });
        fixture.WaitForNextFrames(2);
        fixture.OnEngineThread([]
        {
            CHECK_FALSE(GetPhysics().Raycast({{}, {1, 0, 0}}, 12.0f).has_value());
        });
        fixture.Stop();
    }, 35000, 1536);
}

TEST_CASE("Dynamic box falls onto a static floor with its local center offset", "[native][physics-service][box-center]")
{
    constexpr f32 STEP_SECONDS = 1.0f / 60.0f;
    const auto boxLayer = GENERATE(u8{0}, u8{1});
    const f32 centerY = GENERATE(0.0f, 0.75f);
    PhysicsService physics({.MaxBodies = 16, .ObjectLayerCount = 2});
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

TEST_CASE("Contact friction changes sliding on a slope", "[native][physics-service][physics-material]")
{
    const auto slideDistance = [](const f32 boxFriction, const f32 rampFriction)
    {
        PhysicsService physics;
        const auto slope = glm::angleAxis(0.22f, glm::vec3(0, 0, 1));
        const auto ramp = physics.AddBox({.Rotation = slope}, {10, 0.5f, 3}, {}, BodyMotion::Static, PhysicsMaterialProperties{.Friction = rampFriction});
        REQUIRE(ramp != BodyHandle{});
        const BodyTransform start{.Position = {0, 1.1f, 0}, .Rotation = slope};
        const auto box = physics.AddBox(start, {0.5f, 0.5f, 0.5f}, {}, BodyMotion::Dynamic, PhysicsMaterialProperties{.Friction = boxFriction});
        REQUIRE(box != BodyHandle{});
        for (i32 step = 0; step < 90; ++step) REQUIRE(physics.Step(1.0f / 60.0f));
        const auto pose = physics.GetBodyTransform(box);
        REQUIRE(pose.has_value());
        return -pose->Position.x;
    };

    CHECK(slideDistance(0.0f, 1.0f) > 1.0f);
    CHECK(slideDistance(1.0f, 0.0f) > 1.0f);
    CHECK(slideDistance(1.0f, 1.0f) < 0.3f);
}

TEST_CASE("Scene physics materials change bounce without replacing bodies", "[native][physics-service][physics-material][engine-integration][isolated]")
{
    Isolated([]
    {
        constexpr i32 CONTROL = 11;
        constexpr i32 BOUNCY = 12;
        constexpr i32 PHYSICS_MATERIAL_TYPE = 7203;
        const std::string bounceId = "bouncy-material";
        const auto materialField = [](const std::string& id) { return SerializedField("_material", SerializedField("Id", id)); };
        const auto transformAt = [](const f32 x, const f32 y)
        {
            auto transform = SerializedField("_position", VectorFields(x, y, 0));
            transform.update(SerializedField("_scale", VectorFields(1, 1, 1)));
            return SceneBehaviour(PROBE_TRANSFORM, transform);
        };
        NativeEngineFixture fixture(rei::internal::engine::EditorMode, "physics-materials", [&](TemporaryDirectory& files)
        {
            PrepareEngineResources(files, "physics-materials", nlohmann::json::array({
                SceneObject(10, "Floor", nlohmann::json::array({
                    transformAt(0, -0.5f),
                    SceneBehaviour(BOX_COLLIDER_ID, SerializedField("_size", VectorFields(18, 1, 5)))
                })),
                SceneObject(CONTROL, "Control", nlohmann::json::array({
                    transformAt(-3, 3),
                    SceneBehaviour(BOX_COLLIDER_ID), SceneBehaviour(PHYSICS_BODY_ID)
                })),
                SceneObject(BOUNCY, "Bouncy", nlohmann::json::array({
                    transformAt(3, 3),
                    SceneBehaviour(BOX_COLLIDER_ID, materialField(bounceId)), SceneBehaviour(PHYSICS_BODY_ID)
                }))
            }), {{bounceId, bounceId, JsonAsset({
                {"DataAssetTypeId", PHYSICS_MATERIAL_TYPE},
                {"SerializedData", SerializedField("_bounciness", 0.9f)}
            })}});
        });
        fixture.Start();
        const auto bodyAt = [](const f32 x)
        {
            CAPTURE(x);
            const auto hit = GetPhysics().Raycast({{x, 6, 0}, {0, -1, 0}}, 7.0f);
            REQUIRE(hit.has_value());
            return hit->Body;
        };
        const auto measureBounce = [](const BodyHandle body, const BodyHandle other = {})
        {
            auto& physics = GetPhysics();
            f32 peak = 0;
            bool reachedFloor = false;
            for (i32 step = 0; step < 100; ++step)
            {
                REQUIRE(physics.Step(1.0f / 60.0f));
                const auto pose = physics.GetBodyTransform(body);
                REQUIRE(pose.has_value());
                reachedFloor |= pose->Position.y < 0.65f;
                if (reachedFloor) peak = std::max(peak, pose->Position.y);
                if (other != BodyHandle{} && step >= 48)
                {
                    const auto control = physics.GetBodyTransform(other);
                    REQUIRE(control.has_value());
                    CHECK(control->Position.y < 0.65f);
                }
            }
            REQUIRE(reachedFloor);
            return peak;
        };
        BodyHandle control;
        fixture.WaitForNextFrames(2);
        fixture.OnEngineThread([&]
        {
            const auto bouncyEntity = GetEntityManager().GetBySceneId(BOUNCY);
            const auto registry = GetInternalWorld()->GetRegistry();
            REQUIRE(registry->IsAlive(bouncyEntity));
            REQUIRE(registry->Get<BoxCollider>(bouncyEntity).GetMaterial().IsLoaded());
            control = bodyAt(-3);
            CHECK(measureBounce(bodyAt(3), control) > 1.6f);
            auto& manager = GetEntityManager();
            auto& behaviours = manager.GetBehaviourRegistry();
            behaviours.SetBehaviourData(manager.GetBySceneId(CONTROL), behaviours.GetId<BoxCollider>(), materialField(bounceId));
        });

        fixture.WaitForNextFrames(2);
        fixture.OnEngineThread([&]
        {
            CHECK(bodyAt(-3) == control);
            REQUIRE(GetPhysics().SetBodyTransform(control, {.Position = {-3, 3, 0}}));
            CHECK(measureBounce(control) > 1.6f);
            REQUIRE(GetAssetManager().TrySetLoadedAssetData(bounceId, SerializedField("_bounciness", 0.0f)));
        });
        fixture.WaitForNextFrames(2);
        fixture.OnEngineThread([&]
        {
            for (i32 step = 0; step < 120; ++step) REQUIRE(GetPhysics().Step(1.0f / 60.0f));
            CHECK(bodyAt(-3) == control);
            REQUIRE(GetPhysics().SetBodyTransform(control, {.Position = {-3, 3, 0}}));
            CHECK(measureBounce(control) < 0.67f);
        });
        fixture.Stop();
    }, 35000, 1536);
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
            const auto hit = GetPhysics().Raycast({{x, 4, 0}, {0, -1, 0}}, 6.0f);
            REQUIRE(hit.has_value());
            return hit->Body;
        };
        std::array<BodyHandle, X.size()> targets;
        std::array<BodyHandle, X.size()> strikers;

        fixture.WaitForNextFrames(2);
        fixture.OnEngineThread([&]
        {
            auto& physics = GetPhysics();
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
            auto& physics = GetPhysics();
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

TEST_CASE("PhysicsBody applies an impulse to its registered dynamic body", "[native][physics-service][physics-impulse][engine-integration][isolated]")
{
    Isolated([]
    {
        NativeEngineFixture fixture(rei::internal::engine::EditorMode, "physics-impulse", [](TemporaryDirectory& files)
        {
            auto entities = nlohmann::json::array();
            for (i32 id = 1; id <= 4; ++id)
            {
                auto transform = SerializedField("_position", VectorFields(static_cast<f32>(id - 1) * 8.0f, 5, 0));
                transform.update(SerializedField("_scale", VectorFields(1, 1, 1)));
                auto body = SerializedField("_mass", id == 2 ? 4.0f : 1.0f);
                if (id == 3) body.update(SerializedField("_motion", static_cast<i32>(BodyMotion::Static)));
                auto behaviours = nlohmann::json::array({SceneBehaviour(PROBE_TRANSFORM, transform), SceneBehaviour(PHYSICS_BODY_ID, body)});
                if (id != 4) behaviours.push_back(SceneBehaviour(BOX_COLLIDER_ID));
                entities.push_back(SceneObject(id, "Impulse target", behaviours));
            }
            PrepareEngineResources(files, "physics-impulse", entities);
        });
        fixture.App->StartAction = []
        {
            ECS_WORLD(GetInternalWorld());
            const auto entity = GetEntityManager().GetBySceneId(1);
            CHECK_FALSE(GET(entity, PhysicsBody).ApplyImpulse({6, 0, 0}));
            CHECK_FALSE(GET(entity, PhysicsBody).GetVelocity());
        };
        fixture.Start();
        fixture.WaitForNextFrames(2);
        fixture.OnEngineThread([]
        {
            ECS_WORLD(GetInternalWorld());
            auto& physics = GetPhysics();
            auto& entities = GetEntityManager();
            const auto impulse = math::Vector3{6, 0, 0};
            const auto getBody = [&](const i32 id) -> PhysicsBody&
            {
                const auto entity = entities.GetBySceneId(id);
                REQUIRE(HAS(entity, PhysicsBody));
                return GET(entity, PhysicsBody);
            };
            const auto handleAt = [&](const f32 x)
            {
                const auto hit = physics.Raycast({{x, 8, 0}, {0, -1, 0}}, 4.0f);
                REQUIRE(hit.has_value());
                return hit->Body;
            };
            const auto light = handleAt(0);
            const auto heavy = handleAt(8);
            CHECK_FALSE(physics.ApplyImpulse(handleAt(16), impulse));
            CHECK_FALSE(physics.ApplyImpulse({}, impulse));
            CHECK_FALSE(physics.ApplyImpulse(light, {}));
            CHECK_FALSE(physics.ApplyImpulse(light, {std::numeric_limits<f32>::infinity(), 0, 0}));
            CHECK_FALSE(getBody(3).ApplyImpulse(impulse));
            CHECK_FALSE(getBody(4).ApplyImpulse(impulse));
            CHECK_FALSE(getBody(3).GetVelocity());
            CHECK_FALSE(getBody(4).GetVelocity());
            CHECK_FALSE(physics.GetBodyVelocity({}));
            const auto resting = getBody(1).GetVelocity();
            REQUIRE(resting.has_value());
            CHECK(resting->Linear.Length() == 0.0f);
            CHECK(resting->Angular.Length() == 0.0f);
            REQUIRE(getBody(1).ApplyImpulse(impulse));
            REQUIRE(getBody(2).ApplyImpulse(impulse));
            const auto lightVelocity = getBody(1).GetVelocity();
            const auto heavyVelocity = getBody(2).GetVelocity();
            REQUIRE(lightVelocity.has_value());
            REQUIRE(heavyVelocity.has_value());
            CHECK(lightVelocity->Linear.x == Catch::Approx(6.0f));
            CHECK(heavyVelocity->Linear.x == Catch::Approx(1.5f));
            CHECK(lightVelocity->Angular.Length() == 0.0f);

            for (i32 step = 0; step < 20; ++step) REQUIRE(physics.Step(1.0f / 60.0f));
            const auto lightPose = physics.GetBodyTransform(light);
            const auto heavyPose = physics.GetBodyTransform(heavy);
            REQUIRE(lightPose.has_value());
            REQUIRE(heavyPose.has_value());
            CHECK(lightPose->Position.x > 1.8f);
            CHECK(heavyPose->Position.x - 8.0f == Catch::Approx(lightPose->Position.x / 4.0f).margin(0.01f));
            CHECK(lightPose->Rotation.w == Catch::Approx(1.0f));

            REQUIRE(getBody(2).ApplyAngularImpulse({0, -2, 0}));
            const auto spinning = getBody(2).GetVelocity();
            REQUIRE(spinning.has_value());
            CHECK(spinning->Angular.y == Catch::Approx(-3.0f));
            CHECK(spinning->Linear.x > 1.4f);
            REQUIRE(getBody(2).ResetMotion());
            const auto stopped = getBody(2).GetVelocity();
            REQUIRE(stopped.has_value());
            CHECK(stopped->Linear.Length() == 0.0f);
            CHECK(stopped->Angular.Length() == 0.0f);
            REQUIRE(physics.Step(1.0f / 60.0f));
            const auto reset = physics.GetBodyTransform(heavy);
            REQUIRE(reset.has_value());
            CHECK(reset->Position.x == Catch::Approx(heavyPose->Position.x));
            CHECK(reset->Position.y == Catch::Approx(heavyPose->Position.y - 0.0027f).margin(0.001f));

            CHECK_FALSE(getBody(3).SetVelocity({}));
            CHECK_FALSE(getBody(4).SetVelocity({}));
            REQUIRE(getBody(2).SetVelocity({.Linear = {-2, 0, 0}, .Angular = {0, 3, 0}}));
            REQUIRE(physics.Step(0.02f));
            const auto assignedPose = physics.GetBodyTransform(heavy);
            REQUIRE(assignedPose.has_value());
            CHECK(assignedPose->Position.x == Catch::Approx(reset->Position.x - 0.04f).margin(0.001f));
            CHECK(assignedPose->Rotation.y == Catch::Approx(0.03f).margin(0.001f));

            getBody(1).Disable();
            CHECK_FALSE(getBody(1).ApplyImpulse(impulse));
            CHECK_FALSE(getBody(1).GetVelocity());
            entities.DeleteBehaviour(entities.GetBySceneId(2), entities.GetBehaviourRegistry().GetId<BoxCollider>());
        });

        fixture.WaitForNextFrames(2);
        fixture.OnEngineThread([]
        {
            ECS_WORLD(GetInternalWorld());
            const auto entity = GetEntityManager().GetBySceneId(2);
            CHECK_FALSE(GET(entity, PhysicsBody).ApplyImpulse({6, 0, 0}));
            CHECK_FALSE(GET(entity, PhysicsBody).GetVelocity());
        });
        fixture.Stop();
    }, 35000, 1536);
}

TEST_CASE("Applying an impulse at a world point preserves translation and controls spin", "[native][physics-service][physics-impulse]")
{
    PhysicsService physics;
    const math::Vector3 impulse{4.0f, 0.0f, 0.0f};
    const math::Vector3 origins[] = {{10, 7, -6}, {10, 7, 0}, {10, 7, 6}};
    const f32 offsets[] = {0.0f, 0.3f, -0.3f};
    std::array<BodyHandle, 3> boxes;
    for (size_t index = 0; index < boxes.size(); ++index)
    {
        boxes[index] = physics.AddBox({.Position = origins[index]}, {0.5f, 0.5f, 0.5f}, {}, BodyMotion::Dynamic, {}, 0, 1.0f);
        REQUIRE(boxes[index] != BodyHandle{});
        REQUIRE(physics.ApplyImpulse(boxes[index], impulse, origins[index] + math::Vector3{0, 0, offsets[index]}));
    }
    const auto obstacle = physics.AddStaticBox({.HalfExtents = {0.5f, 0.5f, 0.5f}});
    REQUIRE(obstacle != BodyHandle{});
    CHECK_FALSE(physics.ApplyImpulse(obstacle, impulse, {}));
    CHECK_FALSE(physics.ApplyImpulse({}, impulse, {}));
    CHECK_FALSE(physics.ApplyImpulse(boxes[0], {}, origins[0]));
    CHECK_FALSE(physics.ApplyImpulse(boxes[0], impulse, {std::numeric_limits<f32>::quiet_NaN(), 0, 0}));

    for (i32 step = 0; step < 8; ++step) REQUIRE(physics.Step(1.0f / 60.0f));
    const auto center = physics.GetBodyTransform(boxes[0]);
    const auto positive = physics.GetBodyTransform(boxes[1]);
    const auto negative = physics.GetBodyTransform(boxes[2]);
    REQUIRE(center.has_value());
    REQUIRE(positive.has_value());
    REQUIRE(negative.has_value());
    CHECK(center->Position.x > 10.45f);
    CHECK(positive->Position.x == Catch::Approx(center->Position.x).margin(0.005f));
    CHECK(negative->Position.x == Catch::Approx(center->Position.x).margin(0.005f));
    CHECK(center->Rotation.w == Catch::Approx(1.0f));
    CHECK(positive->Rotation.y > 0.3f);
    CHECK(negative->Rotation.y == Catch::Approx(-positive->Rotation.y));
}

TEST_CASE("A timed force accumulates and stops at its simulation-time limit", "[native][physics-service][physics-force]")
{
    PhysicsService physics;
    constexpr f32 stepSeconds = 1.0f / 60.0f;
    const math::Vector3 halfExtents{0.5f, 0.5f, 0.5f};
    const auto body = physics.AddBox({}, halfExtents, {}, BodyMotion::Dynamic, {}, 0, 1.0f);
    const auto staticBody = physics.AddBox({.Position = {0, 0, 5}}, halfExtents, BodyMotion::Static);
    REQUIRE(body != BodyHandle{});
    REQUIRE(staticBody != BodyHandle{});
    const math::Vector3 force{60, 0, 0};
    CHECK_FALSE(physics.ApplyForce(staticBody, force, 0.025f));
    CHECK_FALSE(physics.ApplyForce({}, force, 0.025f));
    CHECK_FALSE(physics.ApplyForce(body, {}, 0.025f));
    CHECK_FALSE(physics.ApplyForce(body, force, 0.0f));
    CHECK_FALSE(physics.ApplyForce(body, force, -1.0f));
    CHECK_FALSE(physics.ApplyForce(body, force, std::numeric_limits<f32>::infinity()));
    REQUIRE(physics.ApplyForce(body, force, 0.025f));
    REQUIRE(physics.ApplyForce(body, force, 0.025f));

    const auto stepAndReadX = [&]
    {
        REQUIRE(physics.Step(stepSeconds));
        const auto pose = physics.GetBodyTransform(body);
        REQUIRE(pose.has_value());
        return pose->Position.x;
    };
    const auto first = stepAndReadX();
    const auto second = stepAndReadX();
    const auto third = stepAndReadX();
    CHECK(first == Catch::Approx(2.0f * stepSeconds).margin(0.001f));
    CHECK(second - first == Catch::Approx(3.0f * stepSeconds).margin(0.001f));
    CHECK(third - second == Catch::Approx(second - first).margin(0.001f));

    REQUIRE(physics.ApplyForce(body, force, 1.0f));
    REQUIRE(physics.ResetBodyMotion(body));
    CHECK(stepAndReadX() == Catch::Approx(third).margin(0.0001f));
    REQUIRE(physics.ApplyForce(body, force, 1.0f));
    REQUIRE(physics.RemoveBody(body));
    const auto replacement = physics.AddBox({}, halfExtents, {}, BodyMotion::Dynamic, {}, 0, 1.0f);
    REQUIRE(replacement != BodyHandle{});
    REQUIRE(physics.Step(stepSeconds));
    const auto pose = physics.GetBodyTransform(replacement);
    REQUIRE(pose.has_value());
    CHECK(pose->Position.x == 0.0f);
}

TEST_CASE("A sustained force follows its point on the body", "[native][physics-service][physics-force]")
{
    PhysicsService physics;
    const math::Vector3 force{6, 0, 0};
    const math::Vector3 halfExtents{0.5f, 0.5f, 0.5f};
    const math::Vector3 centerStart{10, 7, -6};
    const math::Vector3 edgeStart{10, 7, 0};
    const math::Vector3 movedStart{10, 7, 6};
    const math::Vector3 edgeOffset{0, 0, 0.3f};
    const auto center = physics.AddBox({.Position = centerStart}, halfExtents, {}, BodyMotion::Dynamic, {}, 0, 1.0f);
    const auto edge = physics.AddBox({.Position = edgeStart}, halfExtents, {}, BodyMotion::Dynamic, {}, 0, 1.0f);
    const auto moved = physics.AddBox({.Position = movedStart}, halfExtents, {}, BodyMotion::Dynamic, {}, 0, 1.0f);
    REQUIRE(center != BodyHandle{});
    REQUIRE(edge != BodyHandle{});
    REQUIRE(moved != BodyHandle{});
    CHECK_FALSE(physics.ApplyForce(center, force, {0, std::numeric_limits<f32>::quiet_NaN(), 0}, 0.35f));
    REQUIRE(physics.ApplyForce(center, force, centerStart, 0.35f));
    REQUIRE(physics.ApplyForce(edge, force, edgeStart + edgeOffset, 0.35f));
    REQUIRE(physics.ApplyForce(moved, force, movedStart + edgeOffset, 0.35f));

    // Rotating the attached point onto the force axis removes its lever arm.
    const auto movedRotation = glm::angleAxis(glm::half_pi<f32>(), glm::vec3(0, 1, 0));
    REQUIRE(physics.SetBodyTransform(moved, {.Position = {10, 7, 9}, .Rotation = movedRotation}));
    for (i32 step = 0; step < 15; ++step) REQUIRE(physics.Step(1.0f / 60.0f));

    const auto centerPose = physics.GetBodyTransform(center);
    const auto edgePose = physics.GetBodyTransform(edge);
    const auto movedPose = physics.GetBodyTransform(moved);
    REQUIRE(centerPose.has_value());
    REQUIRE(edgePose.has_value());
    REQUIRE(movedPose.has_value());
    CHECK(centerPose->Position.x > 10.16f);
    CHECK(edgePose->Position.x == Catch::Approx(centerPose->Position.x).margin(0.002f));
    CHECK(movedPose->Position.x == Catch::Approx(centerPose->Position.x).margin(0.002f));
    CHECK(centerPose->Rotation.w == Catch::Approx(1.0f));
    CHECK(edgePose->Rotation.y > 0.10f);
    CHECK(std::abs(glm::dot(movedPose->Rotation, movedRotation)) == Catch::Approx(1.0f).margin(0.0001f));

    REQUIRE(physics.ResetBodyMotion(moved));
    const math::Vector3 shiftedStart{10, 7, 9};
    REQUIRE(physics.SetBodyTransform(moved, {.Position = shiftedStart}));
    REQUIRE(physics.ApplyForce(moved, force, shiftedStart, 0.35f));
    REQUIRE(physics.SetBoxShape(moved, halfExtents, {0, 0, 0.25f}));
    for (i32 step = 0; step < 15; ++step) REQUIRE(physics.Step(1.0f / 60.0f));
    const auto shifted = physics.GetBodyTransform(moved);
    REQUIRE(shifted.has_value());
    CHECK(shifted->Rotation.y < -0.08f);
}

TEST_CASE("Trigger overlaps survive sleep and produce one transition per pair", "[native][physics-service][physics-trigger]")
{
    PhysicsService physics;
    constexpr f32 step = 1.0f / 60.0f;
    const auto floor = physics.AddBox({.Position = {0, -0.5f, 0}}, {8, 0.5f, 3}, BodyMotion::Static);
    const auto zone = physics.AddBox({.Position = {0, 1, 0}}, {1, 1, 1}, {}, BodyMotion::Static, {}, 0, std::nullopt, true);
    const auto body = physics.AddBox({.Position = {-3, 0.55f, 0}}, {0.5f, 0.5f, 0.5f}, {}, BodyMotion::Dynamic, {.Friction = 0}, 0, 1.0f);
    REQUIRE(floor != BodyHandle{});
    REQUIRE(zone != BodyHandle{});
    REQUIRE(body != BodyHandle{});

    const auto drainTriggers = [&]
    {
        auto events = physics.DrainColliderEvents();
        std::erase_if(events, [](const ColliderEvent& event) { return event.Kind != ColliderEventKind::Trigger; });
        return events;
    };
    const auto checkEvent = [&](const bool entered)
    {
        const auto events = drainTriggers();
        REQUIRE(events.size() == 1);
        CHECK(events[0].First == zone);
        CHECK(events[0].Second == body);
        CHECK(events[0].Entered == entered);
    };
    REQUIRE(physics.SetBodyVelocity(body, {.Linear = {5, 0, 0}}));
    for (i32 i = 0; i < 100; ++i) REQUIRE(physics.Step(step));
    const auto moved = physics.GetBodyTransform(body);
    REQUIRE(moved.has_value());
    CHECK(moved->Position.x > 2.0f);
    const auto passed = drainTriggers();
    REQUIRE(passed.size() == 2);
    CHECK(passed[0].Entered);
    CHECK_FALSE(passed[1].Entered);
    CHECK(passed[0].First == zone);
    CHECK(passed[0].Second == body);

    REQUIRE(physics.ResetBodyMotion(body));
    REQUIRE(physics.SetBodyTransform(body, {.Position = {0, 0.55f, 0}}));
    REQUIRE(physics.Step(step));
    checkEvent(true);
    for (i32 i = 0; i < 150; ++i) REQUIRE(physics.Step(step));
    CHECK(drainTriggers().empty());

    REQUIRE(physics.SetBodyTrigger(zone, false));
    REQUIRE(physics.Step(step));
    checkEvent(false);
    REQUIRE(physics.SetBodyTrigger(zone, true));
    REQUIRE(physics.Step(step));
    checkEvent(true);
    REQUIRE(physics.RemoveBody(body));
    checkEvent(false);
    REQUIRE(physics.Step(step));
    CHECK(drainTriggers().empty());
}

TEST_CASE("Collision layers filter solid contacts and trigger overlaps", "[native][physics-service][physics-layers]")
{
    PhysicsService physics;
    CHECK_FALSE(physics.ConfigureCollisionLayers(R"({"layers":[],"disabled":[[0,42]]})"));
    REQUIRE(physics.ConfigureCollisionLayers(R"({"layers":[{"id":8,"name":"Wall"},{"id":9,"name":"Volume"},{"id":10,"name":"Pass"}],"disabled":[[8,10],[10,9]]})"));
    CHECK(physics.ResolveCollisionLayer(10) == 10);
    CHECK(physics.ResolveCollisionLayer(255) == 0);
    CHECK(physics.ResolveCollisionLayer(-1) == 0);

    const PhysicsMaterialProperties slick{.Friction = 0};
    const auto floor = physics.AddBody({.Position = {0, -0.5f, 0}}, BoxShape{{8, 0.5f, 20}, {}}, BodyMotion::Static, slick);
    const auto wall = physics.AddBody({.Position = {0, 1, 2}}, BoxShape{{8, 1, 0.2f}, {}}, BodyMotion::Static, slick, 8);
    const auto trigger = physics.AddBody({.Position = {0, 1, 0}}, BoxShape{{8, 1, 0.5f}, {}}, BodyMotion::Static, slick, 9, {}, true);
    const auto blocked = physics.AddBody({.Position = {-3, 0.51f, -2.5f}}, BoxShape{{0.5f, 0.5f, 0.5f}, {}}, BodyMotion::Dynamic, slick, 0, 1.0f);
    const auto passing = physics.AddBody({.Position = {3, 0.51f, -2.5f}}, BoxShape{{0.5f, 0.5f, 0.5f}, {}}, BodyMotion::Dynamic, slick, 10, 1.0f);
    for (const auto handle : {floor, wall, trigger, blocked, passing}) REQUIRE(handle != BodyHandle{});
    REQUIRE(physics.SetBodyVelocity(blocked, {.Linear = {0, 0, 5}}));
    REQUIRE(physics.SetBodyVelocity(passing, {.Linear = {0, 0, 5}}));
    for (i32 i = 0; i < 75; ++i) REQUIRE(physics.Step(1.0f / 60.0f));
    CHECK(physics.GetBodyTransform(blocked)->Position.z == Catch::Approx(1.3f).margin(0.04f));
    CHECK(physics.GetBodyTransform(passing)->Position.z > 3.0f);

    const auto events = physics.DrainColliderEvents();
    const auto count = [&](BodyHandle obstacle, BodyHandle body, ColliderEventKind kind, bool entered)
    {
        return std::ranges::count_if(events, [&](const ColliderEvent& event)
        {
            return event.First == obstacle && event.Second == body && event.Kind == kind && event.Entered == entered;
        });
    };
    CHECK(count(wall, blocked, ColliderEventKind::Collision, true) == 1);
    CHECK(count(trigger, blocked, ColliderEventKind::Trigger, true) == 1);
    CHECK(count(trigger, blocked, ColliderEventKind::Trigger, false) == 1);
    CHECK(count(wall, passing, ColliderEventKind::Collision, true) == 0);
    CHECK(count(trigger, passing, ColliderEventKind::Trigger, true) == 0);

    REQUIRE(physics.SetBodyLayer(blocked, 10));
    REQUIRE(physics.SetBodyVelocity(blocked, {.Linear = {0, 0, 5}}));
    for (i32 i = 0; i < 30; ++i) REQUIRE(physics.Step(1.0f / 60.0f));
    CHECK(physics.GetBodyTransform(blocked)->Position.z > 3.0f);
}

TEST_CASE("Sphere radius and local center affect raycasts and resize in place", "[native][physics-service][physics-sphere]")
{
    SphereCollider collider;
    CHECK_FALSE(collider.SetBounds({}, -1.0f));
    REQUIRE(collider.SetBounds({0.5f, 0, 0}, 0.5f));
    const auto scaled = std::get<SphereShape>(collider.GetBodyShape({2, 1, 1}));
    CHECK(scaled.Radius == 1.0f);
    CHECK(scaled.Center.x == 1.0f);

    PhysicsService physics;
    CHECK(physics.AddBody({}, SphereShape{0.0f, {}}, BodyMotion::Static) == BodyHandle{});
    const auto sphere = physics.AddBody({}, scaled, BodyMotion::Static);
    REQUIRE(sphere != BodyHandle{});
    CHECK_FALSE(physics.Raycast({{1.8f, 0.8f, -4}, {0, 0, 1}}, 8.0f));
    const auto before = physics.Raycast({{1, 0, -4}, {0, 0, 1}}, 8.0f);
    REQUIRE(before.has_value());
    CHECK(math::Vector3::Distance(before->Normal, {0, 0, -1}) < 1e-5f);
    CHECK(before->Body == sphere);
    CHECK(before->Distance == Catch::Approx(3.0f));
    REQUIRE(physics.SetBodyShape(sphere, SphereShape{0.5f, scaled.Center}));
    const auto after = physics.Raycast({{1, 0, -4}, {0, 0, 1}}, 8.0f);
    REQUIRE(after.has_value());
    CHECK(after->Body == sphere);
    CHECK(after->Distance == Catch::Approx(3.5f));
}

TEST_CASE("Solid collision transitions survive resting and end on separation or removal", "[native][physics-service][physics-collision]")
{
    PhysicsService physics;
    constexpr f32 step = 1.0f / 60.0f;
    const auto floor = physics.AddBox({.Position = {0, -0.5f, 0}}, {2, 0.5f, 2}, BodyMotion::Static);
    const auto sensor = physics.AddBody({.Position = {0, 1, 0}}, SphereShape{0.7f, {}}, BodyMotion::Static, {}, 0, std::nullopt, true);
    const auto body = physics.AddBody({.Position = {0, 3, 0}}, SphereShape{0.5f, {}}, BodyMotion::Dynamic, {}, 0, 1.0f);
    REQUIRE(floor != BodyHandle{});
    REQUIRE(sensor != BodyHandle{});
    REQUIRE(body != BodyHandle{});
    const auto expectCollision = [&](const bool entered, const bool expectTriggerEntry = false)
    {
        auto events = physics.DrainColliderEvents();
        if (expectTriggerEntry) CHECK(std::ranges::any_of(events, [&](const ColliderEvent& event)
        {
            return event.Kind == ColliderEventKind::Trigger && event.Entered && event.First == sensor && event.Second == body;
        }));
        std::erase_if(events, [](const ColliderEvent& event) { return event.Kind != ColliderEventKind::Collision; });
        REQUIRE(events.size() == 1);
        CHECK(events[0].First == floor);
        CHECK(events[0].Second == body);
        CHECK(events[0].Entered == entered);
    };
    const auto settle = [&]
    {
        for (i32 i = 0; i < 120; ++i) REQUIRE(physics.Step(step));
    };
    settle();
    expectCollision(true, true);
    settle();
    CHECK(physics.DrainColliderEvents().empty());
    const auto pose = physics.GetBodyTransform(body);
    REQUIRE(pose.has_value());
    CHECK(pose->Position.y == Catch::Approx(0.5f).margin(0.025f));

    REQUIRE(physics.SetBodyTransform(floor, {.Position = {8, -0.5f, 0}}));
    REQUIRE(physics.Step(step));
    expectCollision(false);
    REQUIRE(physics.SetBodyTransform(floor, {.Position = {0, -0.5f, 0}}));
    REQUIRE(physics.SetBodyTransform(body, {.Position = {0, 2, 0}}));
    settle();
    expectCollision(true);
    REQUIRE(physics.RemoveBody(floor));
    expectCollision(false);
    REQUIRE(physics.Step(step));
    CHECK(physics.DrainColliderEvents().empty());
}

TEST_CASE("Setting body velocities replaces both values and preserves scheduled loads", "[native][physics-service][physics-velocity]")
{
    PhysicsService physics;
    const auto body = physics.AddBox({.Position = {0, 5, 0}}, {0.5f, 0.5f, 0.5f}, {}, BodyMotion::Dynamic, {}, 0, 1.0f);
    const auto fixed = physics.AddBox({}, {0.5f, 0.5f, 0.5f}, BodyMotion::Static);
    REQUIRE(body != BodyHandle{});
    REQUIRE(fixed != BodyHandle{});
    CHECK_FALSE(physics.SetBodyVelocity({}, {}));
    CHECK_FALSE(physics.SetBodyVelocity(fixed, {}));
    REQUIRE(physics.SetBodyVelocity(body, {.Linear = {-2, 0, 1}, .Angular = {1, 3, -2}}));
    const auto before = physics.GetBodyVelocity(body);
    REQUIRE(before.has_value());
    CHECK(before->Linear.x == -2.0f);
    CHECK(before->Linear.z == 1.0f);
    CHECK(before->Angular.x == 1.0f);
    CHECK(before->Angular.y == 3.0f);
    CHECK(before->Angular.z == -2.0f);

    constexpr auto invalid = std::numeric_limits<f32>::quiet_NaN();
    CHECK_FALSE(physics.SetBodyVelocity(body, {.Linear = {invalid, 0, 0}}));
    CHECK_FALSE(physics.SetBodyVelocity(body, {.Angular = {0, invalid, 0}}));
    const auto afterInvalid = physics.GetBodyVelocity(body);
    REQUIRE(afterInvalid.has_value());
    CHECK(afterInvalid->Linear.x == before->Linear.x);
    CHECK(afterInvalid->Angular.y == before->Angular.y);

    REQUIRE(physics.ApplyForce(body, {4, 0, 0}, 0.5f));
    REQUIRE(physics.ApplyTorque(body, {0, 2, 0}, 0.5f));
    REQUIRE(physics.SetBodyVelocity(body, {}));
    const auto stopped = physics.GetBodyVelocity(body);
    REQUIRE(stopped.has_value());
    CHECK(stopped->Linear.Length() == 0.0f);
    CHECK(stopped->Angular.Length() == 0.0f);
    REQUIRE(physics.Step(0.02f));
    const auto next = physics.GetBodyVelocity(body);
    REQUIRE(next.has_value());
    CHECK(next->Linear.x == Catch::Approx(0.08f).margin(0.001f));
    CHECK(next->Angular.y == Catch::Approx(0.24f).margin(0.001f));

    REQUIRE(physics.RemoveBody(body));
    CHECK_FALSE(physics.SetBodyVelocity(body, {}));
}

TEST_CASE("An angular impulse changes rotation speed from the first step", "[native][physics-service][physics-angular-impulse]")
{
    PhysicsService physics;
    constexpr f32 stepSeconds = 0.02f;
    const math::Vector3 halfExtents{0.5f, 0.5f, 0.5f};
    const math::Vector3 impulseStart{2, 5, 3};
    const math::Vector3 torqueStart{-2, 5, 3};
    const math::Vector3 impulse{0, 0.5f, 0};
    const auto impulseBody = physics.AddBox({.Position = impulseStart}, halfExtents, {}, BodyMotion::Dynamic, {}, 0, 1.0f);
    const auto torqueBody = physics.AddBox({.Position = torqueStart}, halfExtents, {}, BodyMotion::Dynamic, {}, 0, 1.0f);
    const auto staticBody = physics.AddBox({}, halfExtents, BodyMotion::Static);
    REQUIRE(impulseBody != BodyHandle{});
    REQUIRE(torqueBody != BodyHandle{});
    REQUIRE(staticBody != BodyHandle{});
    CHECK_FALSE(physics.ApplyAngularImpulse({}, impulse));
    CHECK_FALSE(physics.ApplyAngularImpulse(staticBody, impulse));
    CHECK_FALSE(physics.ApplyAngularImpulse(impulseBody, {}));
    CHECK_FALSE(physics.ApplyAngularImpulse(impulseBody, {0, std::numeric_limits<f32>::quiet_NaN(), 0}));

    REQUIRE(physics.ApplyAngularImpulse(impulseBody, impulse));
    REQUIRE(physics.ApplyTorque(torqueBody, impulse / 0.1f, 0.1f));

    const auto readYaw = [&](const BodyHandle body, const math::Vector3& start)
    {
        const auto pose = physics.GetBodyTransform(body);
        REQUIRE(pose.has_value());
        CHECK(pose->Position.x == Catch::Approx(start.x));
        CHECK(pose->Position.z == Catch::Approx(start.z));
        return 2.0f * std::atan2(pose->Rotation.y, pose->Rotation.w);
    };

    REQUIRE(physics.Step(stepSeconds));
    const f32 impulseFirst = readYaw(impulseBody, impulseStart);
    const f32 torqueFirst = readYaw(torqueBody, torqueStart);
    CHECK(impulseFirst == Catch::Approx(0.06f).margin(0.001f));
    CHECK(torqueFirst == Catch::Approx(0.012f).margin(0.001f));

    for (i32 step = 0; step < 4; ++step) REQUIRE(physics.Step(stepSeconds));
    const f32 impulseBeforeCoast = readYaw(impulseBody, impulseStart);
    const f32 torqueBeforeCoast = readYaw(torqueBody, torqueStart);
    REQUIRE(physics.Step(stepSeconds));
    const f32 impulseCoast = readYaw(impulseBody, impulseStart) - impulseBeforeCoast;
    const f32 torqueCoast = readYaw(torqueBody, torqueStart) - torqueBeforeCoast;
    CHECK(impulseCoast == Catch::Approx(impulseFirst).margin(0.001f));
    CHECK(torqueCoast == Catch::Approx(impulseCoast).margin(0.001f));

    REQUIRE(physics.ResetBodyMotion(impulseBody));
    const f32 yawAfterReset = readYaw(impulseBody, impulseStart);
    REQUIRE(physics.Step(stepSeconds));
    CHECK(readYaw(impulseBody, impulseStart) == Catch::Approx(yawAfterReset));
}

TEST_CASE("Timed torque spins a body in place and stops accelerating when it expires", "[native][physics-service][physics-torque]")
{
    PhysicsService physics;
    constexpr f32 stepSeconds = 0.02f;
    const math::Vector3 start{2, 5, 3};
    const math::Vector3 halfExtents{0.5f, 0.5f, 0.5f};
    const math::Vector3 torque{0, 5, 0};
    const auto body = physics.AddBox({.Position = start}, halfExtents, {}, BodyMotion::Dynamic, {}, 0, 1.0f);
    const auto staticBody = physics.AddBox({}, halfExtents, BodyMotion::Static);
    REQUIRE(body != BodyHandle{});
    REQUIRE(staticBody != BodyHandle{});
    CHECK_FALSE(physics.ApplyTorque({}, torque, 0.03f));
    CHECK_FALSE(physics.ApplyTorque(staticBody, torque, 0.03f));
    CHECK_FALSE(physics.ApplyTorque(body, {}, 0.03f));
    CHECK_FALSE(physics.ApplyTorque(body, {0, std::numeric_limits<f32>::infinity(), 0}, 0.03f));
    CHECK_FALSE(physics.ApplyTorque(body, torque, 0.0f));
    CHECK_FALSE(physics.ApplyTorque(body, torque, std::numeric_limits<f32>::quiet_NaN()));
    REQUIRE(physics.ApplyTorque(body, torque, 0.03f));
    REQUIRE(physics.ApplyTorque(body, torque, 0.03f));

    const auto stepAndReadYaw = [&](const BodyHandle target)
    {
        REQUIRE(physics.Step(stepSeconds));
        const auto pose = physics.GetBodyTransform(target);
        REQUIRE(pose.has_value());
        CHECK(pose->Position.x == Catch::Approx(start.x));
        CHECK(pose->Position.z == Catch::Approx(start.z));
        return 2.0f * std::atan2(pose->Rotation.y, pose->Rotation.w);
    };
    const auto first = stepAndReadYaw(body);
    const auto second = stepAndReadYaw(body);
    const auto third = stepAndReadYaw(body);
    CHECK(first == Catch::Approx(0.024f).margin(0.0002f));
    CHECK(second - first == Catch::Approx(0.036f).margin(0.0002f));
    CHECK(third - second == Catch::Approx(second - first).margin(0.0002f));

    REQUIRE(physics.ApplyTorque(body, torque, 1.0f));
    REQUIRE(physics.ResetBodyMotion(body));
    CHECK(stepAndReadYaw(body) == Catch::Approx(third).margin(0.0001f));
    REQUIRE(physics.ApplyTorque(body, torque, 1.0f));
    REQUIRE(physics.RemoveBody(body));
    CHECK_FALSE(physics.ApplyTorque(body, torque, 1.0f));
    const auto replacement = physics.AddBox({.Position = start}, halfExtents, {}, BodyMotion::Dynamic, {}, 0, 1.0f);
    REQUIRE(replacement != BodyHandle{});
    CHECK(stepAndReadYaw(replacement) == 0.0f);
}

TEST_CASE("Resetting a body's motion preserves its world pose", "[native][physics-service][physics-reset]")
{
    PhysicsService physics;
    const auto obstacle = physics.AddStaticBox({.Transform = {.Position = {1.4f, 9, 0.6f}}, .HalfExtents = {0.25f, 2, 0.25f}});
    const auto body = physics.AddBox({.Position = {0, 9, 0}}, {0.5f, 0.5f, 0.5f}, BodyMotion::Dynamic);
    REQUIRE(obstacle != BodyHandle{});
    REQUIRE(body != BodyHandle{});
    CHECK_FALSE(physics.ResetBodyMotion(obstacle));
    CHECK_FALSE(physics.ResetBodyMotion({}));
    REQUIRE(physics.ApplyImpulse(body, {9600, 0, 0}));
    for (i32 step = 0; step < 16; ++step) REQUIRE(physics.Step(1.0f / 60.0f));
    const auto before = physics.GetBodyTransform(body);
    REQUIRE(before.has_value());
    CHECK(std::abs(before->Rotation.w) < 0.999f);

    // Move clear of the obstacle without clearing the velocity from the collision.
    const BodyTransform start{.Position = {-4, 8, 2}, .Rotation = before->Rotation};
    REQUIRE(physics.SetBodyTransform(body, start));
    REQUIRE(physics.ResetBodyMotion(body));
    const auto reset = physics.GetBodyTransform(body);
    REQUIRE(reset.has_value());
    CHECK(glm::vec3(reset->Position) == glm::vec3(start.Position));
    CHECK(std::abs(glm::dot(reset->Rotation, start.Rotation)) == Catch::Approx(1.0f));
    for (i32 step = 0; step < 12; ++step) REQUIRE(physics.Step(1.0f / 60.0f));
    const auto after = physics.GetBodyTransform(body);
    REQUIRE(after.has_value());
    CHECK(after->Position.x == Catch::Approx(start.Position.x));
    CHECK(after->Position.z == Catch::Approx(start.Position.z));
    CHECK(after->Position.y == Catch::Approx(7.79f).margin(0.02f));
    CHECK(std::abs(glm::dot(after->Rotation, start.Rotation)) == Catch::Approx(1.0f));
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
    const math::Vector3 invalidCenter{0, std::numeric_limits<f32>::infinity(), 0};
    CHECK(physics.AddBox(BOX.Transform, BOX.HalfExtents, invalidCenter, BodyMotion::Static) == BodyHandle{});

    const auto original = physics.AddStaticBox(BOX);
    REQUIRE(original != BodyHandle{});
    CHECK(physics.AddStaticBox(BOX) == BodyHandle{});
    CHECK_FALSE(physics.SetBoxHalfExtents(original, {0.0f, 1.0f, 1.0f}));
    CHECK_FALSE(physics.SetBoxShape(original, BOX.HalfExtents, invalidCenter));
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
    PhysicsService physics;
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
    PhysicsService physics;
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

TEST_CASE("SphereCast catches a step edge missed by a ray", "[native][physics-service][physics-spherecast]")
{
    PhysicsService physics;
    REQUIRE(physics.ConfigureCollisionLayers(R"({"layers":[{"id":8,"name":"Steps"}],"disabled":[]})"));
    const BodyTransform stepPose{.Position = {10, 0, 0}};
    const auto step = physics.AddBox(stepPose, {1, 0.25f, 1}, BodyMotion::Static, 8);
    REQUIRE(step != BodyHandle{});

    const math::Ray ray{{11.25f, 3, 0}, {0, -2, 0}};
    CHECK_FALSE(physics.Raycast(ray, 4, {"Steps"}).has_value());
    CHECK_FALSE(physics.SphereCast(ray, 0.5f, 2, {"Steps"}).has_value());
    CHECK_FALSE(physics.SphereCast(ray, 0.5f, 4, {"Default"}).has_value());
    const auto edgeHit = physics.SphereCast(ray, 0.5f, 4, {"Steps"});
    REQUIRE(edgeHit.has_value());
    CHECK(edgeHit->Body == step);
    CHECK(edgeHit->Position.x == Catch::Approx(11.0f).margin(0.08f));
    CHECK(edgeHit->Position.y == Catch::Approx(0.25f).margin(0.08f));
    CHECK(edgeHit->Distance == Catch::Approx(2.32f).margin(0.08f));
    CHECK(edgeHit->Normal.Length() == Catch::Approx(1.0f));
    CHECK(edgeHit->Normal.x > 0.25f);
    CHECK(edgeHit->Normal.y > 0.6f);

    const auto faceHit = physics.SphereCast({{10, 3, 0}, {0, -1, 0}}, 0.5f, 4);
    REQUIRE(faceHit.has_value());
    CHECK(faceHit->Position.y == Catch::Approx(0.25f).margin(0.001f));
    CHECK(faceHit->Distance == Catch::Approx(2.25f).margin(0.001f));
    CHECK(faceHit->Normal.y == Catch::Approx(1.0f));
}

TEST_CASE("SphereCast filters Ignore Raycast and reports initial overlaps at zero distance", "[native][physics-service][physics-spherecast]")
{
    PhysicsService physics;
    constexpr auto ignoredLayer = CollisionLayerConfiguration::IGNORE_RAYCAST_LAYER;
    const auto body = physics.AddBox({}, {1, 1, 1}, BodyMotion::Static, ignoredLayer);
    REQUIRE(body != BodyHandle{});
    const math::Ray ray{{0, 1.2f, 0}, {0, -1, 0}};
    CHECK_FALSE(physics.SphereCast(ray, 0.5f, 4).has_value());
    CHECK_FALSE(physics.SphereCast(ray, 0.0f, 4, {"Ignore Raycast"}).has_value());
    CHECK_FALSE(physics.SphereCast(ray, -1, 4, {"Ignore Raycast"}).has_value());
    CHECK_FALSE(physics.SphereCast(ray, std::numeric_limits<f32>::infinity(), 4, {"Ignore Raycast"}).has_value());
    const auto hit = physics.SphereCast(ray, 0.5f, 4, {"Ignore Raycast"});
    REQUIRE(hit.has_value());
    CHECK(hit->Body == body);
    CHECK(hit->Distance == 0.0f);
    CHECK(hit->Position.y == Catch::Approx(1.0f).margin(0.001f));
    CHECK(hit->Normal.y == Catch::Approx(1.0f));
}

TEST_CASE("OverlapSphere finds nearby bodies and filters them by layer name", "[native][physics-service][physics-overlap]")
{
    PhysicsService physics;
    REQUIRE(physics.ConfigureCollisionLayers(R"({"layers":[{"id":8,"name":"Nearby"}],"disabled":[[0,8]]})"));
    const auto nearDefault = physics.AddBox({.Position = {-0.5f, 0, 0}}, {0.2f, 0.2f, 0.2f}, BodyMotion::Static);
    const auto nearCustom = physics.AddBody({.Position = {1.15f, 0, 0}}, SphereShape{0.25f, {}}, BodyMotion::Static, {}, 8);
    const auto nearTrigger = physics.AddBody({.Position = {0, 0, 0.5f}}, BoxShape{{0.2f, 0.2f, 0.2f}, {}},
        BodyMotion::Static, {}, CollisionLayerConfiguration::IGNORE_RAYCAST_LAYER, {}, true);
    const auto outsideSphere = physics.AddBox({.Position = {1.05f, 1.05f, 0}}, {0.1f, 0.1f, 0.1f}, BodyMotion::Static);
    REQUIRE(nearDefault != BodyHandle{});
    REQUIRE(nearCustom != BodyHandle{});
    REQUIRE(nearTrigger != BodyHandle{});
    REQUIRE(outsideSphere != BodyHandle{});

    const auto all = physics.OverlapSphere({}, 1);
    REQUIRE(all.size() == 3);
    CHECK(std::ranges::any_of(all, [&](const OverlapHit& hit) { return hit.Body == nearDefault; }));
    CHECK(std::ranges::any_of(all, [&](const OverlapHit& hit) { return hit.Body == nearCustom; }));
    CHECK(std::ranges::any_of(all, [&](const OverlapHit& hit) { return hit.Body == nearTrigger; }));
    CHECK(std::ranges::all_of(all, [](const OverlapHit& hit) { return hit.Entity == ecs::NULL_ENTITY; }));

    const auto filtered = physics.OverlapSphere({}, 1, {"Nearby", "Nearby", "Unknown"});
    REQUIRE(filtered.size() == 1);
    CHECK(filtered.front().Body == nearCustom);
    CHECK(physics.OverlapSphere({}, 1, {}).empty());
    CHECK(physics.OverlapSphere({}, 1, {"Unknown"}).empty());
    CHECK(physics.OverlapSphere({}, 0).empty());
    CHECK(physics.OverlapSphere({}, -1).empty());
    CHECK(physics.OverlapSphere({}, std::numeric_limits<f32>::infinity()).empty());
    CHECK(physics.OverlapSphere({std::numeric_limits<f32>::quiet_NaN(), 0, 0}, 1).empty());

    REQUIRE(physics.RemoveBody(nearCustom));
    CHECK(physics.OverlapSphere({}, 1, {"Nearby"}).empty());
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

TEST_CASE("Play applies Jolt poses to dynamic transforms without resending them", "[native][physics-service][physics-body][engine-integration][isolated]")
{
    Isolated([]
    {
        NativeEngineFixture fixture(rei::internal::engine::PlayMode, "physics-pose", PrepareDynamicHierarchy);
        fixture.Start();
        fixture.WaitForNextFrames(2);

        BodyHandle parentBody;
        BodyHandle childBody;
        BodyHandle staticBody;
        const auto parentRotation = glm::angleAxis(0.6f, glm::vec3(0, 1, 0));
        const auto childRotation = glm::angleAxis(0.45f, glm::vec3(1, 0, 0));
        fixture.OnEngineThread([&]
        {
            auto& physics = GetPhysics();
            const auto bodyAt = [&](const f32 x)
            {
                CAPTURE(x);
                const auto hit = physics.Raycast({{x, 64, 0}, {0, -1, 0}}, 128);
                REQUIRE(hit.has_value());
                return hit->Body;
            };
            parentBody = bodyAt(0);
            childBody = bodyAt(7.6f);
            staticBody = bodyAt(-6);
            CHECK(staticBody != parentBody);
            REQUIRE(physics.SetBodyTransform(parentBody, {.Position = {2, 30, 0}, .Rotation = parentRotation}));
            REQUIRE(physics.SetBodyTransform(childBody, {.Position = {10, 30, 0}, .Rotation = childRotation}));
            std::this_thread::sleep_for(std::chrono::milliseconds(100));
        });

        fixture.WaitForNextFrames(3);
        fixture.OnEngineThread([&]
        {
            const auto world = GetInternalWorld()->GetRegistry();
            const auto& parent = world->Get<Transform>(GetEntityManager().GetBySceneId(21));
            auto& child = world->Get<Transform>(GetEntityManager().GetBySceneId(22));
            const auto& follower = world->Get<Transform>(GetEntityManager().GetBySceneId(23));
            const auto& physics = GetPhysics();

            const auto checkPose = [&](const BodyHandle body, const Transform& transform, const f32 expectedX, const glm::quat& expectedRotation)
            {
                const auto pose = physics.GetBodyTransform(body);
                REQUIRE(pose.has_value());
                CHECK(pose->Position.x == Catch::Approx(expectedX).margin(1e-4f));
                CHECK(pose->Position.y < 29.98f);
                CHECK(std::abs(glm::dot(pose->Rotation, expectedRotation)) == Catch::Approx(1).margin(1e-4f));
                const auto position = transform.GetWorldPosition();
                CHECK(glm::length(glm::vec3(position - pose->Position)) < 1e-4f);
                CHECK(std::abs(glm::dot(transform.GetWorldRotation(), pose->Rotation)) == Catch::Approx(1).margin(1e-4f));
            };
            checkPose(parentBody, parent, 2, parentRotation);
            checkPose(childBody, child, 10, childRotation);
            const auto childHit = physics.Raycast({{11.6f, 64, 0}, {0, -1, 0}}, 128);
            REQUIRE(childHit.has_value());
            CHECK(childHit->Body == childBody);
            CHECK_FALSE(physics.Raycast({{10, 64, 0}, {0, -1, 0}}, 128).has_value());
            CHECK(child.GetLocalScale().y == 1.25f);

            const auto staticPose = physics.GetBodyTransform(staticBody);
            REQUIRE(staticPose.has_value());
            const auto followerPosition = follower.GetWorldPosition();
            CHECK(staticPose->Position.x == Catch::Approx(followerPosition.x).margin(1e-4f));
            CHECK(staticPose->Position.z == Catch::Approx(followerPosition.z).margin(1e-4f));

            child.SetWorldPosition({14, child.GetWorldPosition().y, 0});
        });

        fixture.WaitForNextFrames(2);
        fixture.OnEngineThread([&]
        {
            const auto pose = GetPhysics().GetBodyTransform(childBody);
            REQUIRE(pose.has_value());
            CHECK(pose->Position.x == Catch::Approx(14).margin(1e-4f));
            const auto child = GetEntityManager().GetBySceneId(22);
            GetInternalWorld()->GetRegistry()->Get<BoxCollider>(child).Disable();
        });

        fixture.WaitForNextFrames(2);
        fixture.OnEngineThread([&]
        {
            CHECK_FALSE(GetPhysics().GetBodyTransform(childBody).has_value());
            const auto child = GetEntityManager().GetBySceneId(22);
            GetInternalWorld()->GetRegistry()->Get<BoxCollider>(child).Enable();
        });

        fixture.WaitForNextFrames(2);
        fixture.OnEngineThread([&]
        {
            auto& physics = GetPhysics();
            const auto hit = physics.Raycast({{15.6f, 64, 0}, {0, -1, 0}}, 128);
            REQUIRE(hit.has_value());
            REQUIRE(hit->Body != childBody);
            childBody = hit->Body;
            REQUIRE(physics.SetBodyTransform(childBody, {.Position = {18, 30, 0}, .Rotation = childRotation}));
        });

        fixture.WaitForNextFrames(2);
        fixture.OnEngineThread([&]
        {
            const auto pose = GetPhysics().GetBodyTransform(childBody);
            REQUIRE(pose.has_value());
            CHECK(pose->Position.x == Catch::Approx(18).margin(1e-4f));
            const auto child = GetEntityManager().GetBySceneId(22);
            const auto& transform = GetInternalWorld()->GetRegistry()->Get<Transform>(child);
            CHECK(transform.GetWorldPosition().x == Catch::Approx(18).margin(1e-4f));
        });
        fixture.Stop();
    }, 35000, 1536);
}

TEST_CASE("Scene PhysicsBody sets collider motion as the component changes", "[native][physics-service][physics-body][engine-integration][isolated]")
{
    Isolated([]
    {
        NativeEngineFixture fixture(rei::internal::engine::EditorMode, "physics-body", PrepareBoxScene);
        fixture.Start();
        BodyHandle previousBody;
        const auto checkMotion = [&](const BodyMotion motion)
        {
            fixture.WaitForNextFrames(2);
            fixture.OnEngineThread([&]
            {
                auto& physics = GetPhysics();
                const auto hit = physics.Raycast({{}, {1, 0, 0}}, 12.0f);
                REQUIRE(hit.has_value());
                if (previousBody != BodyHandle{})
                {
                    CHECK(hit->Body != previousBody);
                    CHECK_FALSE(physics.GetBodyTransform(previousBody).has_value());
                }
                previousBody = hit->Body;
                const auto start = physics.GetBodyTransform(previousBody);
                REQUIRE(start.has_value());
                for (i32 step = 0; step < 30; ++step) REQUIRE(physics.Step(1.0f / 60.0f));
                const auto pose = physics.GetBodyTransform(previousBody);
                REQUIRE(pose.has_value());
                if (motion == BodyMotion::Dynamic) CHECK(pose->Position.y < start->Position.y - 0.8f);
                else CHECK(pose->Position.y == Catch::Approx(start->Position.y));
            });
        };
        const auto setMotion = [&](const BodyMotion motion)
        {
            fixture.OnEngineThread([&]
            {
                auto& manager = GetEntityManager();
                const auto child = manager.GetBySceneId(8);
                auto& registry = manager.GetBehaviourRegistry();
                const auto id = registry.GetId<PhysicsBody>();
                registry.SetBehaviourData(child, id, SerializedField("_motion", static_cast<i32>(motion)));
                CHECK(registry.GetBehaviourData(child, id).at("_motion") == static_cast<i32>(motion));
            });
        };

        checkMotion(BodyMotion::Static);
        fixture.OnEngineThread([]
        {
            auto& manager = GetEntityManager();
            const auto& settings = manager.AddBehaviour<PhysicsBody>(manager.GetBySceneId(8));
            CHECK(settings.GetMotion() == BodyMotion::Dynamic);
        });
        checkMotion(BodyMotion::Dynamic);
        setMotion(BodyMotion::Static);
        checkMotion(BodyMotion::Static);
        setMotion(BodyMotion::Dynamic);
        checkMotion(BodyMotion::Dynamic);

        fixture.OnEngineThread([]
        {
            const auto child = GetEntityManager().GetBySceneId(8);
            GetInternalWorld()->GetRegistry()->Get<PhysicsBody>(child).Disable();
        });
        checkMotion(BodyMotion::Static);
        fixture.OnEngineThread([]
        {
            const auto child = GetEntityManager().GetBySceneId(8);
            GetInternalWorld()->GetRegistry()->Get<PhysicsBody>(child).Enable();
        });
        checkMotion(BodyMotion::Dynamic);
        fixture.OnEngineThread([]
        {
            auto& manager = GetEntityManager();
            manager.DeleteBehaviour(manager.GetBySceneId(8), manager.GetBehaviourRegistry().GetId<PhysicsBody>());
        });
        checkMotion(BodyMotion::Static);
        fixture.Stop();
    }, 35000, 1536);
}

TEST_CASE("Scene box colliders sync changed poses and shapes and disappear on unload", "[native][physics-service][box-center][engine-integration][isolated]")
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

            const auto child = GetEntityManager().GetBySceneId(8);
            GetEntityManager().GetBehaviourRegistry().SetBehaviourData(child, BOX_COLLIDER_ID,
                SerializedField("_center", VectorFields(3, 0, 0)));
        });

        fixture.WaitForNextFrames(2);
        fixture.OnEngineThread([&]
        {
            CHECK_FALSE(GetPhysics().Raycast(ray, 9.0f).has_value());
            const auto hit = GetPhysics().Raycast(ray, 16.0f);
            REQUIRE(hit.has_value());
            CHECK(hit->Distance == Catch::Approx(12.0f));
            CHECK(hit->Body == initialBody);

            const auto parent = GetEntityManager().GetBySceneId(7);
            GetInternalWorld()->GetRegistry()->Get<Transform>(parent).SetRotation(math::Vector3(0, 0, 90));
        });

        fixture.WaitForNextFrames(2);
        fixture.OnEngineThread([&]
        {
            CHECK_FALSE(GetPhysics().Raycast(ray, 12.0f).has_value());
            const auto hit = GetPhysics().Raycast({{0, 8, 0}, {1, 0, 0}}, 12.0f);
            REQUIRE(hit.has_value());
            CHECK(hit->Distance == Catch::Approx(7.0f).margin(1e-4f));
            CHECK(hit->Body == initialBody);

            const auto child = GetEntityManager().GetBySceneId(8);
            GetEntityManager().GetBehaviourRegistry().SetBehaviourData(child, BOX_COLLIDER_ID,
                SerializedField("_center", VectorFields(0, 0, 0)));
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

TEST_CASE("Capsule shape supports a spherical limit and rejects invalid dimensions", "[native][physics-service][physics-capsule]")
{
    PhysicsService physics;
    const BodyTransform pose{.Position = {3, 0, 0}};
    CHECK(physics.AddBody(pose, CapsuleShape{0.0f, 1.0f, {}}, BodyMotion::Static) == BodyHandle{});
    CHECK(physics.AddBody(pose, CapsuleShape{0.5f, -1.0f, {}}, BodyMotion::Static) == BodyHandle{});
    const auto capsule = physics.AddBody(pose, CapsuleShape{0.5f, 1.0f, {0, 0.25f, 0}}, BodyMotion::Static);
    REQUIRE(capsule != BodyHandle{});
    const math::Ray ray{{3, 4, 0}, {0, -1, 0}};
    const auto hit = physics.Raycast(ray, 8);
    REQUIRE(hit.has_value());
    CHECK(hit->Distance == Catch::Approx(2.25f));
    CHECK(physics.SetBodyShape(capsule, CapsuleShape{0.5f, 0.0f, {0, 0.25f, 0}}));
    const auto shortened = physics.Raycast(ray, 8);
    REQUIRE(shortened.has_value());
    CHECK(shortened->Body == capsule);
    CHECK(shortened->Distance == Catch::Approx(3.25f));
}

TEST_CASE("Capsule viewport handles independently resize radius and height", "[native][capsule-edit][physics-gizmos][engine-integration][gl][isolated]")
{
    Isolated([]
    {
        NativeEngineFixture engine(rei::internal::engine::EditorMode, "capsule handles", PrepareRenderResources, true);
        engine.WindowSettings = {"Capsule edit", 720, 480, true, false, false};
        engine.Start();

        ecs::Entity entity = ecs::NULL_ENTITY;
        const math::Vector3 origin{0, 0, 5};
        const math::Vector3 center{0.15f, -0.1f, 0.12f};
        const math::Vector3 scale{1.5f, 1.2f, 0.8f};
        const auto rotation = glm::angleAxis(0.29f, glm::vec3(0, 0, 1));
        const auto right = math::Vector3::Right().Rotate(rotation);
        const auto up = math::Vector3::Up().Rotate(rotation);
        const auto worldCenter = origin + (center * scale).Rotate(rotation);
        constexpr f32 INITIAL_RADIUS = 0.45f;
        constexpr f32 INITIAL_HEIGHT = 2.2f;
        constexpr f32 GROWN_RADIUS = 0.65f;
        constexpr f32 GROWN_HEIGHT = 3.0f;
        std::vector<u64> actions;
        engine.OnEngineThread([&]
        {
            GetEditorEventsRelay().EditorActionRecordedEvent.append([&](const u64 id) { actions.push_back(id); });
            GetEditorEventsRelay().GridRenderSettingsReceivedEvent(render::GridRenderSettings{false, false, false, 0});
            CreateCamera();
            entity = CreateEntity("capsule for editing");
            ECS_WORLD(GetInternalWorld());
            auto& transform = GET(entity, Transform);
            transform.SetLocalPosition(origin);
            transform.SetLocalScale(scale);
            transform.SetRotation(rotation);
            GetEntityManager().AddBehaviour(entity, CAPSULE_COLLIDER_ID, {});
            REQUIRE(GET(entity, CapsuleCollider).SetBounds(center, INITIAL_RADIUS, INITIAL_HEIGHT));
            GET(entity, editor::SelectedTag);
            Refresh();
        });
        engine.WaitForNextFrames();
        const auto selected = Capture(engine);
        ChangeTransformationMode(editor::EditCapsuleCollider, false);
        engine.WaitForNextFrames();

        const auto move = [](const math::Vector3& point) { return nlohmann::json{{"type", "move"}, {"x", point.x}, {"y", point.y}}; };
        const auto drag = [&](const math::Vector3& start, const math::Vector3& end)
        {
            math::Vector3 from, to;
            engine.OnEngineThread([&]
            {
                const auto camera = render::Camera::GetMainCamera();
                REQUIRE_FALSE(camera.IsNull());
                from = camera.Get().WorldToScreenPosition(start);
                to = camera.Get().WorldToScreenPosition(end);
            });
            const auto events = nlohmann::json::array({move(from), {{"type", "button_down"}}, move(to), {{"type", "button_up"}}});
            REQUIRE(SimulateEditorInput(events.dump().c_str()) == 1);
            engine.WaitForNextFrames();
        };
        const auto checkBounds = [&](const f32 radius, const f32 height)
        {
            ECS_WORLD(GetInternalWorld());
            const auto& capsule = GET(entity, CapsuleCollider);
            CHECK(capsule.GetRadius() == Catch::Approx(radius).margin(0.01f));
            CHECK(capsule.GetHeight() == Catch::Approx(height).margin(0.01f));
            CHECK(glm::vec3(capsule.GetCenter()) == glm::vec3(center));
            const auto data = GetEntityManager().GetBehaviourRegistry().GetBehaviourData(entity, CAPSULE_COLLIDER_ID);
            CHECK(data.at("_radius").get<f32>() == Catch::Approx(radius).margin(0.01f));
            CHECK(data.at("_height").get<f32>() == Catch::Approx(height).margin(0.01f));
            const auto checkHit = [&](const math::Vector3& axis, const f32 extent)
            {
                const auto hit = GetPhysics().Raycast({worldCenter + axis * 5, -axis}, 10);
                REQUIRE(hit.has_value());
                CHECK(hit->Entity == entity);
                CHECK(hit->Distance == Catch::Approx(5.0f - extent).margin(0.03f));
            };
            checkHit(right, radius * scale.x);
            checkHit(up, (height * 0.5f - radius) * scale.y + radius * scale.x);
        };

        const auto editing = Capture(engine);
        CHECK(editing->Pixels != selected->Pixels);
        SaveCapture("capsule-selected.ppm", *selected);
        SaveCapture("capsule-editing.ppm", *editing);
        drag(worldCenter + right * (INITIAL_RADIUS * scale.x), worldCenter + right * (GROWN_RADIUS * scale.x));
        engine.OnEngineThread([&] { checkBounds(GROWN_RADIUS, INITIAL_HEIGHT); REQUIRE(actions.size() == 1); });

        const auto tip = worldCenter + up * ((INITIAL_HEIGHT * 0.5f - GROWN_RADIUS) * scale.y + GROWN_RADIUS * scale.x);
        drag(tip, tip + up * ((GROWN_HEIGHT - INITIAL_HEIGHT) * 0.5f * scale.y));
        engine.OnEngineThread([&]
        {
            checkBounds(GROWN_RADIUS, GROWN_HEIGHT);
            REQUIRE(actions.size() == 2);
            CHECK(GetEngine().GetEditorActions().Undo(actions.back()) == editor::EditorActionReplayResult::Applied);
        });
        engine.WaitForNextFrames();
        engine.OnEngineThread([&]
        {
            checkBounds(GROWN_RADIUS, INITIAL_HEIGHT);
            CHECK(GetEngine().GetEditorActions().Redo(actions.back()) == editor::EditorActionReplayResult::Applied);
        });
        engine.WaitForNextFrames();
        engine.OnEngineThread([&] { checkBounds(GROWN_RADIUS, GROWN_HEIGHT); });
        SaveCapture("capsule-resized.ppm", *Capture(engine));
        engine.Stop();
    }, 35000, 1536);
}

TEST_CASE("Sphere collider handle resizes about its center with one undo action", "[native][sphere-edit][physics-gizmos][engine-integration][gl][isolated]")
{
    Isolated([]
    {
        NativeEngineFixture engine(rei::internal::engine::EditorMode, "sphere radius drag", PrepareRenderResources, true);
        engine.WindowSettings = {"Sphere edit", 720, 480, true, false, false};
        engine.Start();

        ecs::Entity entity = ecs::NULL_ENTITY;
        const math::Vector3 origin{0, 0, 5};
        const math::Vector3 scale{1.2f, 2.0f, 0.6f};
        const math::Vector3 center{0.15f, -0.1f, 0.1f};
        const auto rotation = glm::angleAxis(0.32f, glm::vec3(0, 0, 1));
        const auto direction = math::Vector3(1, 0, 0).Rotate(rotation);
        const auto worldCenter = origin + (center * scale).Rotate(rotation);
        constexpr f32 initialRadius = 0.65f;
        constexpr f32 grownRadius = 0.95f;
        math::Vector3 from, to, screenCenter;
        std::vector<u64> actions;
        engine.OnEngineThread([&]
        {
            GetEditorEventsRelay().EditorActionRecordedEvent.append([&](const u64 id) { actions.push_back(id); });
            GetEditorEventsRelay().GridRenderSettingsReceivedEvent(render::GridRenderSettings{false, false, false, 0});
            CreateCamera();
            entity = CreateEntity("sphere for editing");
            ECS_WORLD(GetInternalWorld());
            auto& transform = GET(entity, Transform);
            transform.SetLocalPosition(origin);
            transform.SetLocalScale(scale);
            transform.SetRotation(rotation);
            GetEntityManager().AddBehaviour(entity, SPHERE_COLLIDER_ID, {});
            REQUIRE(GET(entity, SphereCollider).SetBounds(center, initialRadius));
            GET(entity, editor::SelectedTag);
            Refresh();
        });
        engine.WaitForNextFrames();
        const auto selectedFrame = Capture(engine);
        ChangeTransformationMode(editor::EditSphereCollider, false);
        engine.WaitForNextFrames();
        engine.OnEngineThread([&]
        {
            const auto camera = render::Camera::GetMainCamera();
            REQUIRE_FALSE(camera.IsNull());
            screenCenter = camera.Get().WorldToScreenPosition(worldCenter);
            from = camera.Get().WorldToScreenPosition(worldCenter + direction * (initialRadius * 2));
            to = camera.Get().WorldToScreenPosition(worldCenter + direction * (grownRadius * 2));
        });

        const auto editingFrame = Capture(engine);
        const auto handle = Pixel(*editingFrame, static_cast<i32>(std::round(from.x)), static_cast<i32>(std::round(from.y)));
        CHECK(handle[1] > handle[0] + 40);
        CHECK(handle[1] > handle[2] + 40);
        CHECK(Pixel(*editingFrame, static_cast<i32>(std::round(screenCenter.x)), static_cast<i32>(std::round(screenCenter.y))) != handle);
        REQUIRE(editingFrame->Pixels.size() == selectedFrame->Pixels.size());
        CHECK(editingFrame->Pixels != selectedFrame->Pixels);
        SaveCapture("sphere-before.ppm", *selectedFrame);
        SaveCapture("sphere-after.ppm", *editingFrame);

        size_t greenPixels = 0;
        for (size_t i = 0; i < editingFrame->Pixels.size(); i += 4)
        {
            const auto* pixel = editingFrame->Pixels.data() + i;
            if (pixel[1] > pixel[0] + 40 && pixel[1] > pixel[2] + 40) ++greenPixels;
        }
        CHECK(greenPixels > 400);
        CHECK(greenPixels < 2000);


        const auto move = [](const math::Vector3& point) { return nlohmann::json{{"type", "move"}, {"x", point.x}, {"y", point.y}}; };
        const nlohmann::json down{{"type", "button_down"}}, up{{"type", "button_up"}};
        const auto gesture = [&](const nlohmann::json& events)
        {
            REQUIRE(SimulateEditorInput(events.dump().c_str()) == 1);
            engine.WaitForNextFrames();
        };
        const auto assertRadius = [&](const f32 radius)
        {
            ECS_WORLD(GetInternalWorld());
            const auto& sphere = GET(entity, SphereCollider);
            CHECK(sphere.GetRadius() == Catch::Approx(radius).margin(0.01f));
            const auto serialized = GetEntityManager().GetBehaviourRegistry().GetBehaviourData(entity, SPHERE_COLLIDER_ID);
            CHECK(serialized.at("_radius").get<f32>() == Catch::Approx(radius).margin(0.01f));
            CHECK(glm::vec3(sphere.GetCenter()) == glm::vec3(center));
            CHECK(glm::vec3(GET(entity, Transform).GetLocalScale()) == glm::vec3(scale));
            const auto hit = GetPhysics().Raycast({worldCenter + direction * 4, -direction}, 8);
            REQUIRE(hit.has_value());
            CHECK(hit->Entity == entity);
            CHECK(hit->Distance == Catch::Approx(4.0f - radius * 2).margin(0.03f));
        };

        gesture(nlohmann::json::array({move(from), down, move(to),
            {{"type", "key_down"}, {"code", GLFW_KEY_ESCAPE}}, {{"type", "key_up"}, {"code", GLFW_KEY_ESCAPE}}, up}));
        engine.OnEngineThread([&] { assertRadius(initialRadius); CHECK(actions.empty()); });

        gesture(nlohmann::json::array({move(from), down, move(to), up}));
        engine.OnEngineThread([&]
        {
            assertRadius(grownRadius);
            REQUIRE(actions.size() == 1);
            CHECK(GetEngine().GetEditorActions().Undo(actions.front()) == editor::EditorActionReplayResult::Applied);
        });
        engine.WaitForNextFrames();
        engine.OnEngineThread([&]
        {
            assertRadius(initialRadius);
            CHECK(GetEngine().GetEditorActions().Redo(actions.front()) == editor::EditorActionReplayResult::Applied);
        });
        engine.WaitForNextFrames();
        engine.OnEngineThread([&] { assertRadius(grownRadius); CHECK(actions.size() == 1); });
        engine.Stop();
    }, 35000, 1536);
}

TEST_CASE("Box collider face drag updates raycasts and records one undo action",
    "[native][box-edit][physics-gizmos][engine-integration][gl][isolated]")
{
    Isolated([]
    {
        NativeEngineFixture engine(rei::internal::engine::EditorMode, "box face drag", PrepareRenderResources, true);
        engine.WindowSettings = {"Box edit", 720, 480, true, false, false};
        engine.Start();

        ecs::Entity entity = ecs::NULL_ENTITY;
        const math::Vector3 origin{0, 0, 5};
        const math::Vector3 scale{2.0f, 1.25f, 0.65f};
        const math::Vector3 center{0.2f, -0.1f, 0.15f};
        const math::Vector3 size{2.0f, 1.4f, 1.8f};
        const auto rotation = glm::angleAxis(0.36f, glm::vec3(0, 1, 0)) * glm::angleAxis(0.48f, glm::vec3(0, 0, 1));
        const auto right = math::Vector3(1, 0, 0).Rotate(rotation);
        const auto worldCenter = origin + (center * scale).Rotate(rotation);
        const auto fixedFace = worldCenter - right * (size.x * scale.x * 0.5f);
        const auto movingFace = worldCenter + right * (size.x * scale.x * 0.5f);
        const auto desiredFace = movingFace + right * 1.5f;
        math::Vector3 from, to;
        std::vector<u64> actions;
        engine.OnEngineThread([&]
        {
            GetEditorEventsRelay().EditorActionRecordedEvent.append([&](const u64 id) { actions.push_back(id); });
            GetEditorEventsRelay().GridRenderSettingsReceivedEvent(render::GridRenderSettings{false, false, false, 0});
            CreateCamera();
            entity = CreateEntity("box for editing");
            auto registry = GetInternalWorld()->GetRegistry();
            auto& transform = registry->Get<Transform>(entity);
            transform.SetLocalPosition(origin);
            transform.SetLocalScale(scale);
            transform.SetRotation(rotation);
            GetEntityManager().AddBehaviour(entity, BOX_COLLIDER_ID, {});
            REQUIRE(registry->Get<BoxCollider>(entity).SetBounds(center, size));
            registry->Get<editor::SelectedTag>(entity);
            Refresh();
        });
        engine.WaitForNextFrames();
        ChangeTransformationMode(editor::Movement, true);
        engine.WaitForNextFrames();
        const auto selectedFrame = Capture(engine);
        ChangeTransformationMode(editor::EditBoxCollider, false);
        engine.WaitForNextFrames();
        engine.OnEngineThread([&]
        {
            const auto camera = render::Camera::GetMainCamera();
            REQUIRE_FALSE(camera.IsNull());
            from = camera.Get().WorldToScreenPosition(movingFace);
            to = camera.Get().WorldToScreenPosition(desiredFace);
        });

        const auto frame = Capture(engine);
        const auto handle = Pixel(*frame, static_cast<i32>(std::round(from.x)), static_cast<i32>(std::round(from.y)));
        CHECK(handle[1] > handle[0] + 40);
        CHECK(handle[1] > handle[2] + 40);

        REQUIRE(frame->Pixels.size() == selectedFrame->Pixels.size());
        size_t brighterEdges = 0;
        for (size_t i = 0; i < frame->Pixels.size(); i += 4)
        {
            const auto* selected = selectedFrame->Pixels.data() + i;
            const auto* editing = frame->Pixels.data() + i;
            if (selected[1] > selected[0] + 40 && selected[1] > selected[2] + 40 && editing[1] > selected[1] + 10)
                ++brighterEdges;
        }
        CHECK(brighterEdges > 100);

        const auto move = [](const math::Vector3& point) { return nlohmann::json{{"type", "move"}, {"x", point.x}, {"y", point.y}}; };
        const nlohmann::json down{{"type", "button_down"}}, up{{"type", "button_up"}};
        const auto gesture = [&](const nlohmann::json& events)
        {
            REQUIRE(SimulateEditorInput(events.dump().c_str()) == 1);
            engine.WaitForNextFrames();
        };

        const auto assertGeometry = [&](const f32 localDelta)
        {
            const auto registry = GetInternalWorld()->GetRegistry();
            const auto& box = registry->Get<BoxCollider>(entity);
            CHECK(box.GetCenter().x == Catch::Approx(center.x + localDelta * 0.5f).margin(0.005f));
            CHECK(box.GetCenter().y == center.y);
            CHECK(box.GetCenter().z == center.z);
            CHECK(box.GetSize().x == Catch::Approx(size.x + localDelta).margin(0.01f));
            CHECK(box.GetSize().y == size.y);
            CHECK(box.GetSize().z == size.z);
            CHECK(registry->Has<editor::SelectedTag>(entity));
            const auto& transform = registry->Get<Transform>(entity);
            CHECK(glm::vec3(transform.GetWorldPosition()) == glm::vec3(origin));
            CHECK(glm::vec3(transform.GetLocalScale()) == glm::vec3(scale));

            const auto fixedHit = GetPhysics().Raycast({fixedFace - right * 2, right}, 8);
            REQUIRE(fixedHit.has_value());
            CHECK(fixedHit->Distance == Catch::Approx(2).margin(0.03f));
            const auto movingHit = GetPhysics().Raycast({desiredFace + right * 2, -right}, 8);
            REQUIRE(movingHit.has_value());
            CHECK(movingHit->Body == fixedHit->Body);
            CHECK(movingHit->Distance == Catch::Approx(3.5f - localDelta * scale.x).margin(0.03f));
        };

        gesture(nlohmann::json::array({move(from), down, move(to),
            {{"type", "key_down"}, {"code", GLFW_KEY_ESCAPE}}, {{"type", "key_up"}, {"code", GLFW_KEY_ESCAPE}}, up}));
        engine.OnEngineThread([&] { assertGeometry(0); CHECK(actions.empty()); });

        gesture(nlohmann::json::array({move(from), down, up}));
        engine.OnEngineThread([&] { assertGeometry(0); CHECK(actions.empty()); });

        gesture(nlohmann::json::array({move(from), down, move(to), up}));
        engine.OnEngineThread([&]
        {
            assertGeometry(0.75f);
            REQUIRE(actions.size() == 1);
            CHECK(GetEngine().GetEditorActions().Undo(actions.front()) == editor::EditorActionReplayResult::Applied);
        });
        engine.WaitForNextFrames();
        engine.OnEngineThread([&]
        {
            assertGeometry(0);
            CHECK(GetEngine().GetEditorActions().Redo(actions.front()) == editor::EditorActionReplayResult::Applied);
        });
        engine.WaitForNextFrames();
        engine.OnEngineThread([&] { assertGeometry(0.75f); CHECK(actions.size() == 1); });
        gesture(nlohmann::json::array({{{"type", "key_down"}, {"code", GLFW_KEY_ESCAPE}}, {{"type", "key_up"}, {"code", GLFW_KEY_ESCAPE}}}));
        engine.OnEngineThread([&]
        {
            const auto world = GetInternalWorld();
            const auto controls = world->GetFiltersRegistry()->Get<editor::TransformationControl>()->First();
            const auto& control = world->GetRegistry()->Get<editor::TransformationControl>(controls);
            CHECK(control.Mode == editor::Movement);
            CHECK(control.UseWorldSpace);
        });
        engine.Stop();
    }, 35000, 1536);
}

TEST_CASE("Selected BoxCollider draws a green frame in the editor viewport", "[native][physics-gizmos][box-collider][engine-integration][gl][isolated]")
{
    Isolated([]
    {
        NativeEngineFixture engine(rei::internal::engine::EditorMode, "box collider frame", PrepareRenderResources, true);
        engine.WindowSettings = {"BoxCollider preview", 720, 480, true, false, false};
        engine.Start();

        ecs::Entity box = ecs::NULL_ENTITY;
        engine.OnEngineThread([&]
        {
            GetEditorEventsRelay().GridRenderSettingsReceivedEvent(render::GridRenderSettings{false, false, false, 0});
            const auto registry = GetInternalWorld()->GetRegistry();
            const auto camera = CreateCamera();
            registry->Get<render::Camera>(camera).REI_SET(SerializedField("_backgroundColor",
                {{"r", {{"Value", 0.10f}}}, {"g", {{"Value", 0.12f}}}, {"b", {{"Value", 0.16f}}}, {"a", {{"Value", 1.0f}}}}));

            box = CreateEntity("collider preview");
            auto& transform = registry->Get<Transform>(box);
            transform.SetLocalPosition({0, 0, 5});
            transform.SetLocalScale({1.15f, 0.8f, 1.0f});
            transform.SetRotation(math::Vector3(18, 32, -12));

            auto& renderer = GetEntityManager().AddBehaviour<render::MeshRenderer>(box);
            auto model = GetAssetManager().CreateAsset<render::Model>("preview cube",
                render::CubeVertexObject({}, {1.95f, 1.65f, 1.8f}).GenerateMesh());
            auto material = GetAssetManager().CreateAsset<render::Material>(GetAssetManager().GetById<render::Shader>(REI_SHADER_COLOR_ASSET_ID));
            material->SetColor("_Color", render::Color(0.37f, 0.43f, 0.53f));
            material->SetDepth(true);
            renderer.SetModel(model);
            renderer.SetMaterial(material);
            registry->Get<editor::SelectedTag>(box);
            Refresh();
        });

        const auto before = Capture(engine);
        engine.OnEngineThread([&]
        {
            GetEntityManager().AddBehaviour(box, BOX_COLLIDER_ID, SerializedField("_size", VectorFields(2.2f, 1.8f, 2.0f)));
            Refresh();
        });
        const auto selected = Capture(engine);
        engine.OnEngineThread([&]
        {
            GetEntityManager().GetBehaviourRegistry().SetBehaviourData(box, BOX_COLLIDER_ID,
                SerializedField("_center", VectorFields(1.2f, 0, 0)));
            Refresh();
        });
        const auto offset = Capture(engine);
        engine.OnEngineThread([&]
        {
            GetInternalWorld()->GetRegistry()->Del<editor::SelectedTag>(box);
            Refresh();
        });
        const auto deselected = Capture(engine);
        REQUIRE(selected->Width == before->Width);
        REQUIRE(selected->Height == before->Height);

        const auto greenPixels = [](const CapturedFrame& frame)
        {
            size_t count = 0;
            size_t sumX = 0;
            for (size_t i = 0; i < frame.Pixels.size(); i += 4)
            {
                const auto* rgba = frame.Pixels.data() + i;
                if (rgba[1] <= rgba[0] + 24 || rgba[1] <= rgba[2] + 24) continue;
                ++count;
                sumX += i / 4 % frame.Width;
            }
            return std::pair(count, sumX);
        };
        const auto [selectedCount, selectedSumX] = greenPixels(*selected);
        const auto [offsetCount, offsetSumX] = greenPixels(*offset);
        REQUIRE(selectedCount > greenPixels(*before).first + 100);
        REQUIRE(offsetCount > 100);
        CHECK(offsetSumX / offsetCount > selectedSumX / selectedCount + 30);
        CHECK(greenPixels(*deselected).first == 0);

        SaveCapture("box-before.ppm", *selected);
        SaveCapture("box-after.ppm", *offset);
        engine.Stop();
    }, 35000, 1536);
}
