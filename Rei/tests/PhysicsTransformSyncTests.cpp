#include "pch.h"
#include "Modules/Physics/PhysicsSimulation.h"
#include "support/PhysicsSceneTestSupport.h"
#include "Engine/Services.h"
#include "rei_behaviours/physics/BoxCollider.h"
#include "rei_behaviours/transformation/Transform.h"
#include <chrono>
#include <cmath>
#include <thread>

using namespace rei;
using namespace rei::physics;
using namespace rei::tests;
using rei::physics::internal::GetPhysicsSimulation;

namespace
{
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
            auto& physics = GetPhysicsSimulation();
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
            const auto& physics = GetPhysicsSimulation();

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
            const auto pose = GetPhysicsSimulation().GetBodyTransform(childBody);
            REQUIRE(pose.has_value());
            CHECK(pose->Position.x == Catch::Approx(14).margin(1e-4f));
            const auto child = GetEntityManager().GetBySceneId(22);
            GetInternalWorld()->GetRegistry()->Get<BoxCollider>(child).Disable();
        });

        fixture.WaitForNextFrames(2);
        fixture.OnEngineThread([&]
        {
            CHECK_FALSE(GetPhysicsSimulation().GetBodyTransform(childBody).has_value());
            const auto child = GetEntityManager().GetBySceneId(22);
            GetInternalWorld()->GetRegistry()->Get<BoxCollider>(child).Enable();
        });

        fixture.WaitForNextFrames(2);
        fixture.OnEngineThread([&]
        {
            auto& physics = GetPhysicsSimulation();
            const auto hit = physics.Raycast({{15.6f, 64, 0}, {0, -1, 0}}, 128);
            REQUIRE(hit.has_value());
            REQUIRE(hit->Body != childBody);
            childBody = hit->Body;
            REQUIRE(physics.SetBodyTransform(childBody, {.Position = {18, 30, 0}, .Rotation = childRotation}));
        });

        fixture.WaitForNextFrames(2);
        fixture.OnEngineThread([&]
        {
            const auto pose = GetPhysicsSimulation().GetBodyTransform(childBody);
            REQUIRE(pose.has_value());
            CHECK(pose->Position.x == Catch::Approx(18).margin(1e-4f));
            const auto child = GetEntityManager().GetBySceneId(22);
            const auto& transform = GetInternalWorld()->GetRegistry()->Get<Transform>(child);
            CHECK(transform.GetWorldPosition().x == Catch::Approx(18).margin(1e-4f));
        });
        fixture.Stop();
    }, 35000, 1536);
}
