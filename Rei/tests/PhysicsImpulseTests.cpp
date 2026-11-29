#include "pch.h"
#include "Modules/Physics/Bodies/StaticBoxSettings.h"
#include "Modules/Physics/PhysicsSimulation.h"
#include "support/PhysicsSceneTestSupport.h"
#include "Engine/Services.h"
#include "rei_behaviours/physics/BoxCollider.h"
#include "rei_behaviours/physics/PhysicsBody.h"
#include <array>
#include <limits>

using namespace rei;
using namespace rei::physics;
using namespace rei::tests;
using rei::physics::internal::GetPhysicsSimulation;
using rei::physics::internal::PhysicsSimulation;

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
            auto& physics = GetPhysicsSimulation();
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
    PhysicsSimulation physics;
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
