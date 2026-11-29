#include "pch.h"
#include "support/GeometryTestSupport.h"
#include "support/NativeEngineFixture.h"

#include <limits>

#include "Modules/Physics/PhysicsSimulation.h"
#include "rei_behaviours/physics/PhysicsBody.h"
#include "rei_behaviours/transformation/Transform.h"

using namespace rei;
using namespace rei::physics;
using namespace rei::tests;
using rei::physics::internal::GetPhysicsSimulation;
using rei::physics::internal::PhysicsSimulation;

TEST_CASE("Gravity factor wakes a resting body and reverses gravity", "[native][physics-service][physics-motion-properties]")
{
    constexpr auto step = 1.0f / 60.0f;
    PhysicsSimulation physics({.Gravity = {0, -10, 0}});
    const auto body = physics.AddBox({}, {0.5f, 0.5f, 0.5f}, BodyMotion::Dynamic);
    REQUIRE(body != BodyHandle{});
    const auto stationary = physics.AddBox({.Position = {5, 0, 0}}, {0.5f, 0.5f, 0.5f}, BodyMotion::Static);
    REQUIRE(stationary != BodyHandle{});
    CHECK_FALSE(physics.SetBodyMotionProperties(stationary, {}));
    CHECK_FALSE(physics.SetBodyMotionProperties({}, {}));
    CHECK_FALSE(physics.SetBodyMotionProperties(body, {.GravityFactor = std::numeric_limits<f32>::infinity()}));
    CHECK_FALSE(physics.SetBodyMotionProperties(body, {.LinearDamping = -1.0f}));
    CHECK_FALSE(physics.SetBodyMotionProperties(body, {.AngularDamping = std::numeric_limits<f32>::quiet_NaN()}));

    REQUIRE(physics.SetBodyMotionProperties(body, {.GravityFactor = 0.0f, .LinearDamping = 0.0f}));
    REQUIRE(physics.StepFixed(step, 90));
    REQUIRE(physics.GetBodyVelocity(body));
    CHECK(physics.GetBodyVelocity(body)->Linear.y == 0.0f);
    REQUIRE(physics.SetBodyMotionProperties(body, {.GravityFactor = -2.0f, .LinearDamping = 0.0f}));
    REQUIRE(physics.StepFixed(step, 30));
    REQUIRE(physics.GetBodyVelocity(body));
    CHECK(physics.GetBodyVelocity(body)->Linear.y == Catch::Approx(10.0f).margin(0.01f));
}

TEST_CASE("PhysicsBody motion settings update an existing compound body during Play", "[native][physics-service][physics-motion-properties][engine-integration][isolated]")
{
    Isolated([]
    {
        constexpr i32 CONTROL = 21, COMPOUND = 22, CHILD = 23;
        constexpr i32 BOX = 7312, BODY = 7313;
        const auto motion = [](const f32 gravity, const f32 linear, const f32 angular)
        {
            auto fields = SerializedField("_gravityFactor", gravity);
            fields.update(SerializedField("_linearDamping", linear));
            fields.update(SerializedField("_angularDamping", angular));
            return fields;
        };
        NativeEngineFixture fixture(rei::internal::engine::PlayMode, "motion-properties", [&](TemporaryDirectory& files)
        {
            const auto vec = [](const f32 x, const f32 y, const f32 z)
            {
                return nlohmann::json{{"x", {{"Value", x}}}, {"y", {{"Value", y}}}, {"z", {{"Value", z}}}};
            };
            auto control = SerializedField("_position", vec(-8, 0, 0));
            const auto unitScale = SerializedField("_scale", vec(1, 1, 1));
            control.update(unitScale);
            auto child = SerializedField("_parent", COMPOUND);
            child.update(unitScale);
            PrepareEngineResources(files, "motion-properties", nlohmann::json::array({
                SceneObject(CONTROL, "Standalone", nlohmann::json::array({
                    SceneBehaviour(PROBE_TRANSFORM, control), SceneBehaviour(BOX), SceneBehaviour(BODY, motion(0, 0, 0))
                })),
                SceneObject(COMPOUND, "Compound", nlohmann::json::array({
                    SceneBehaviour(PROBE_TRANSFORM, unitScale), SceneBehaviour(BODY, motion(0, 0, 0))
                })),
                SceneObject(CHILD, "Solid", nlohmann::json::array({SceneBehaviour(PROBE_TRANSFORM, child), SceneBehaviour(BOX)}))
            }));
        });
        fixture.Start();
        fixture.WaitForNextFrames(3);
        BodyHandle control, compound;
        fixture.OnEngineThread([&]
        {
            auto& physics = GetPhysicsSimulation();
            auto& entities = GetEntityManager();
            const auto root = entities.GetBySceneId(COMPOUND);
            control = physics.GetSyncContext().GetDynamicHandle(entities.GetBySceneId(CONTROL));
            compound = physics.GetSyncContext().GetDynamicHandle(root);
            REQUIRE(control != BodyHandle{});
            REQUIRE(compound != BodyHandle{});
            CHECK(physics.GetBodyVelocity(control)->Linear.y == 0.0f);
            CHECK(physics.GetBodyVelocity(compound)->Linear.y == 0.0f);

            const BodyVelocity initial{{4, 0, 0}, {3, 3, 0}};
            REQUIRE(physics.SetBodyVelocity(control, initial));
            REQUIRE(physics.SetBodyVelocity(compound, initial));
            auto edited = motion(-2, 4, 5);
            edited.update(SerializedField("_lockRotationY", true));
            entities.GetBehaviourRegistry().SetBehaviourData(root, BODY, edited);
        });

        const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(4);
        bool changed = false;
        do
        {
            fixture.WaitForNextFrames(3);
            fixture.OnEngineThread([&]
            {
                auto& physics = GetPhysicsSimulation();
                const auto root = GetEntityManager().GetBySceneId(COMPOUND);
                REQUIRE(physics.GetSyncContext().GetDynamicHandle(root) == compound);
                const auto first = physics.GetBodyVelocity(control);
                const auto second = physics.GetBodyVelocity(compound);
                REQUIRE(first);
                REQUIRE(second);
                CHECK(first->Linear.x == Catch::Approx(4.0f).margin(0.001f));
                CHECK(first->Linear.y == 0.0f);
                CHECK(first->Angular.y == Catch::Approx(3.0f).margin(0.001f));
                changed = second->Linear.y > 1.0f && second->Linear.x < 3.0f && second->Angular.x < 2.2f;
                if (changed) CHECK(second->Angular.y == 0.0f);
            });
        } while (!changed && std::chrono::steady_clock::now() < deadline);
        CHECK(changed);
        fixture.OnEngineThread([&]
        {
            auto& entities = GetEntityManager();
            const auto root = entities.GetBySceneId(COMPOUND);
            auto& registry = entities.GetBehaviourRegistry();
            auto locked = nlohmann::json::object();
            for (const auto* name : {"_lockPositionX", "_lockPositionY", "_lockPositionZ",
                "_lockRotationX", "_lockRotationY", "_lockRotationZ"})
                locked.update(SerializedField(name, true));
            registry.SetBehaviourData(root, BODY, locked);
        });
        fixture.WaitForNextFrames(3);
        fixture.OnEngineThread([&]
        {
            ECS_WORLD(GetInternalWorld());
            const auto root = GetEntityManager().GetBySceneId(COMPOUND);
            CHECK(GetPhysicsSimulation().GetDynamicBodyHandle(root) == BodyHandle{});
            CHECK_FALSE(GetPhysicsSimulation().GetBodyTransform(compound));
            const auto center = GET(root, Transform).GetWorldPosition();
            const auto hit = GetPhysicsSimulation().Raycast({center + math::Vector3{0, 0, -3}, {0, 0, 1}}, 6);
            REQUIRE(hit);
            CHECK(hit->Entity == GetEntityManager().GetBySceneId(CHILD));
        });
        fixture.Stop();
    }, 35000, 1536);
}

TEST_CASE("Axis locks filter existing velocity and survive mass and shape edits", "[native][physics-service][physics-motion-properties]")
{
    PhysicsSimulation physics({.Gravity = {0, -10, 0}});
    const auto body = physics.AddBox({}, {0.5f, 0.5f, 0.5f}, BodyMotion::Dynamic);
    REQUIRE(body != BodyHandle{});
    REQUIRE(physics.SetBodyVelocity(body, {{3, 2, 4}, {1, 2, 3}}));
    BodyMotionProperties properties{.LinearDamping = 0, .AngularDamping = 0,
        .LockPosition = {.X = true, .Y = true}, .LockRotation = {.Y = true, .Z = true}};
    REQUIRE(physics.SetBodyMotionProperties(body, properties));
    auto velocity = physics.GetBodyVelocity(body);
    REQUIRE(velocity);
    CheckVector(velocity->Linear, {0, 0, 4});
    CheckVector(velocity->Angular, {1, 0, 0});
    REQUIRE(physics.StepFixed(1.0f / 60, 15));
    const auto pose = physics.GetBodyTransform(body);
    REQUIRE(pose);
    CHECK(pose->Position.x == 0.0f);
    CHECK(pose->Position.y == 0.0f);
    CHECK(pose->Position.z == Catch::Approx(1.0f));
    CHECK(pose->Rotation.x == Catch::Approx(std::sin(0.125f)).margin(0.002f));

    properties.LockPosition.Z = true;
    REQUIRE(physics.SetBodyMotionProperties(body, properties));
    REQUIRE(physics.SetBodyMass(body, 6));
    REQUIRE(physics.SetBoxHalfExtents(body, {1, 1, 1}));
    REQUIRE(physics.ResetBodyMotion(body));
    REQUIRE(physics.ApplyImpulse(body, {12, 0, 12}));
    REQUIRE(physics.ApplyAngularImpulse(body, {4, 4, 4}));
    velocity = physics.GetBodyVelocity(body);
    REQUIRE(velocity);
    CheckVector(velocity->Linear, {});
    CHECK(velocity->Angular.x == Catch::Approx(1.0f));
    CHECK(velocity->Angular.y == 0.0f);
    CHECK(velocity->Angular.z == 0.0f);

    properties.LockRotation.X = true;
    CHECK_FALSE(physics.SetBodyMotionProperties(body, properties));
    properties.LockPosition = {};
    REQUIRE(physics.SetBodyMotionProperties(body, properties));
    REQUIRE(physics.ApplyImpulse(body, {12, 0, 0}));
    velocity = physics.GetBodyVelocity(body);
    REQUIRE(velocity);
    CHECK(velocity->Linear.x == Catch::Approx(2.0f));
}
