#include "pch.h"
#include "Modules/Physics/PhysicsSimulation.h"
#include "support/PhysicsSceneTestSupport.h"
#include "Engine/Services.h"
#include "rei_behaviours/physics/BoxCollider.h"

using namespace rei;
using namespace rei::physics;
using namespace rei::tests;
using rei::physics::internal::GetPhysicsSimulation;
using rei::physics::internal::PhysicsSimulation;

TEST_CASE("Contact friction changes sliding on a slope", "[native][physics-service][physics-material]")
{
    const auto slideDistance = [](const f32 boxFriction, const f32 rampFriction)
    {
        PhysicsSimulation physics;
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
            const auto hit = GetPhysicsSimulation().Raycast({{x, 6, 0}, {0, -1, 0}}, 7.0f);
            REQUIRE(hit.has_value());
            return hit->Body;
        };
        const auto measureBounce = [](const BodyHandle body, const BodyHandle other = {})
        {
            auto& physics = GetPhysicsSimulation();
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
            REQUIRE(GetPhysicsSimulation().SetBodyTransform(control, {.Position = {-3, 3, 0}}));
            CHECK(measureBounce(control) > 1.6f);
            REQUIRE(GetAssetManager().TrySetLoadedAssetData(bounceId, SerializedField("_bounciness", 0.0f)));
        });
        fixture.WaitForNextFrames(2);
        fixture.OnEngineThread([&]
        {
            for (i32 step = 0; step < 120; ++step) REQUIRE(GetPhysicsSimulation().Step(1.0f / 60.0f));
            CHECK(bodyAt(-3) == control);
            REQUIRE(GetPhysicsSimulation().SetBodyTransform(control, {.Position = {-3, 3, 0}}));
            CHECK(measureBounce(control) < 0.67f);
        });
        fixture.Stop();
    }, 35000, 1536);
}
