#include "pch.h"
#include "support/NativeEngineFixture.h"

#include "Modules/Physics/PhysicsSimulation.h"
#include "Modules/Physics/Systems/PhysicsStepSystem.h"
#include "Modules/Render/FrameModelMatrices.h"
#include "Modules/Render/RenderTransform.h"

using namespace rei;
using namespace rei::physics;
using namespace rei::tests;
using rei::physics::internal::GetPhysicsSimulation;
using rei::physics::internal::PhysicsSimulation;

TEST_CASE("Render interpolation uses the last two fixed steps and resets on teleport", "[native][physics-step][physics-interpolation]")
{
    PhysicsSimulation physics({.Gravity = {}});
    PhysicsStepSystem steps(std::make_shared<ecs::World>());
    const ecs::Entity entity{10, 1};
    const auto body = physics.AddBox({}, {0.15f, 0.15f, 0.15f}, BodyMotion::Dynamic);
    REQUIRE(body != BodyHandle{});
    REQUIRE(physics.SetBodyMotionProperties(body, {.LinearDamping = 0.0f, .AngularDamping = 0.0f}));
    REQUIRE(physics.SetBodyVelocity(body, {.Linear = {60, 0, 0}, .Angular = {0, 6, 0}}));
    auto& context = physics.GetSyncContext();
    context.RegisterCollider(body, entity, 0);
    CHECK_FALSE(physics.HasRenderPoses());
    physics.SetBodyInterpolation(entity, body, true);
    CHECK(physics.HasRenderPoses());

    steps.Advance(physics, 2.5 / 60.0);
    physics.SetBodyInterpolation(entity, body, true);
    const auto published = physics.GetRenderPose(entity);
    REQUIRE(published);
    REQUIRE(physics.GetBodyTransform(body));
    CHECK(physics.GetBodyTransform(body)->Position.x == Catch::Approx(2.0f));
    CHECK(published->Position.x == Catch::Approx(1.5f));
    const auto forward = published->Rotation * glm::vec3(0, 0, 1);
    CHECK(forward.x == Catch::Approx(std::sin(0.15f)).margin(0.002f));
    CHECK(forward.z == Catch::Approx(std::cos(0.15f)).margin(0.002f));

    steps.Advance(physics, 0.25 / 60.0);
    REQUIRE(physics.GetRenderPose(entity));
    CHECK(physics.GetRenderPose(entity)->Position.x == Catch::Approx(1.75f));
    const auto hit = physics.Raycast({{2.0f, 0, -2}, {0, 0, 1}}, 4);
    REQUIRE(hit);
    CHECK(hit->Entity == entity);
    CHECK_FALSE(physics.Raycast({{1.5f, 0, -2}, {0, 0, 1}}, 4));

    REQUIRE(physics.SetBodyTransform(body, {.Position = {10, 0, 0}}));
    REQUIRE(physics.GetRenderPose(entity));
    CHECK(physics.GetRenderPose(entity)->Position.x == Catch::Approx(10.0f));
    REQUIRE(physics.RemoveBody(body));
    CHECK_FALSE(physics.GetRenderPose(entity));
    CHECK_FALSE(physics.HasRenderPoses());
}

TEST_CASE("Play interpolates child render matrices and leaves other bodies at the simulated pose", "[native][physics-step][physics-interpolation][engine-integration][isolated]")
{
    Isolated([]
    {
        constexpr i32 ROOT = 31, CHILD = 32, OTHER = 33, BOX = 7312, BODY = 7313;
        NativeEngineFixture fixture(rei::internal::engine::PlayMode, "interpolation", [&](TemporaryDirectory& files)
        {
            const auto vector = [](const f32 x, const f32 y, const f32 z)
            {
                return nlohmann::json{{"x", {{"Value", x}}}, {"y", {{"Value", y}}}, {"z", {{"Value", z}}}};
            };
            const auto transform = [&](const f32 x, const i32 parent)
            {
                auto data = SerializedField("_scale", vector(1, 1, 1));
                data.update(SerializedField("_position", vector(x, 0, 0)));
                if (parent) data.update(SerializedField("_parent", parent));
                return SceneBehaviour(PROBE_TRANSFORM, data);
            };
            PrepareEngineResources(files, "interpolation", nlohmann::json::array({
                SceneObject(ROOT, "Interpolated body", nlohmann::json::array({
                    transform(0, 0), SceneBehaviour(BOX), SceneBehaviour(BODY, SerializedField("_interpolate", true))
                })),
                SceneObject(CHILD, "Visual child", nlohmann::json::array({transform(3, ROOT)})),
                SceneObject(OTHER, "Default body", nlohmann::json::array({
                    transform(10, 0), SceneBehaviour(BOX), SceneBehaviour(BODY)
                }))
            }));
        });
        fixture.BeforeStartAction = [] { REQUIRE(GetPhysicsSimulation().Configure({.Gravity = {}}, "")); };
        fixture.Start();
        fixture.WaitForNextFrames(3);
        fixture.OnEngineThread([&]
        {
            ECS_WORLD(GetInternalWorld());
            const auto root = GetEntityManager().GetBySceneId(ROOT);
            const auto child = GetEntityManager().GetBySceneId(CHILD);
            const auto other = GetEntityManager().GetBySceneId(OTHER);
            auto& physics = GetPhysicsSimulation();
            auto& context = physics.GetSyncContext();
            auto& interpolation = context.GetPoseInterpolation();
            const auto body = context.GetDynamicHandle(root);
            REQUIRE(interpolation.Tracks(root, body));
            REQUIRE(context.GetDynamicHandle(other) != BodyHandle{});
            CHECK_FALSE(interpolation.GetPose(other));
            REQUIRE(physics.SetBodyMotionProperties(body, {.LinearDamping = 0.0f}));
            REQUIRE(physics.SetBodyVelocity(body, {.Linear = {60, 0, 0}}));
            REQUIRE(physics.Step(1.0f / 60.0f));
            interpolation.SetAlpha(0.5f);
            CHECK(render::GetRenderModelMatrix(GET(root, Transform))[3].x == Catch::Approx(0.5f));
            CHECK(render::GetRenderModelMatrix(GET(child, Transform))[3].x == Catch::Approx(3.5f));
            CHECK(render::GetRenderModelMatrix(GET(other, Transform))[3].x == Catch::Approx(10.0f));
            CHECK(GET(child, Transform).GetWorldPosition().x == Catch::Approx(3.0f));
            REQUIRE(physics.GetBodyTransform(body));
            CHECK(physics.GetBodyTransform(body)->Position.x == Catch::Approx(1.0f));

            auto& childTransform = GET(child, Transform);
            render::FrameModelMatrices matrices;
            {
                const render::FrameModelMatrices::Scope frame(matrices);
                CHECK(matrices.Get(childTransform)[3].x == Catch::Approx(3.5f));
                interpolation.SetAlpha(0.75f);
                CHECK(matrices.Get(childTransform)[3].x == Catch::Approx(3.5f));
            }
            CHECK(matrices.Get(childTransform)[3].x == Catch::Approx(3.75f));
            {
                const render::FrameModelMatrices::Scope frame(matrices);
                CHECK(matrices.Get(childTransform)[3].x == Catch::Approx(3.75f));
            }
        });
        fixture.Stop();
    }, 35000, 1536);
}
