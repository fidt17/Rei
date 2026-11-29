#include "pch.h"
#include "Modules/Physics/PhysicsSimulation.h"
#include "support/PhysicsSceneTestSupport.h"
#include "Engine/Services.h"
#include "Modules/Scenes/SceneManager.h"
#include "rei_behaviours/physics/BoxCollider.h"
#include "rei_behaviours/physics/PhysicsBody.h"
#include "rei_behaviours/physics/SphereCollider.h"
#include "rei_behaviours/transformation/Transform.h"

using namespace rei;
using namespace rei::physics;
using namespace rei::tests;
using rei::physics::internal::GetPhysicsSimulation;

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
                auto& physics = GetPhysicsSimulation();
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
            const auto hit = GetPhysicsSimulation().Raycast(ray, 12.0f);
            REQUIRE(hit.has_value());
            CHECK(hit->Distance == Catch::Approx(4.0f));
            initialBody = hit->Body;

            const auto parent = GetEntityManager().GetBySceneId(7);
            GetInternalWorld()->GetRegistry()->Get<Transform>(parent).SetLocalPosition({8, 0, 0});
        });

        fixture.WaitForNextFrames(2);
        fixture.OnEngineThread([&]
        {
            CHECK_FALSE(GetPhysicsSimulation().Raycast(ray, 6.0f).has_value());
            const auto hit = GetPhysicsSimulation().Raycast(ray, 12.0f);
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
            const auto hit = GetPhysicsSimulation().Raycast(ray, 12.0f);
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
            CHECK_FALSE(GetPhysicsSimulation().Raycast(ray, 9.0f).has_value());
            const auto hit = GetPhysicsSimulation().Raycast(ray, 16.0f);
            REQUIRE(hit.has_value());
            CHECK(hit->Distance == Catch::Approx(12.0f));
            CHECK(hit->Body == initialBody);

            const auto parent = GetEntityManager().GetBySceneId(7);
            GetInternalWorld()->GetRegistry()->Get<Transform>(parent).SetRotation(math::Vector3(0, 0, 90));
        });

        fixture.WaitForNextFrames(2);
        fixture.OnEngineThread([&]
        {
            CHECK_FALSE(GetPhysicsSimulation().Raycast(ray, 12.0f).has_value());
            const auto hit = GetPhysicsSimulation().Raycast({{0, 8, 0}, {1, 0, 0}}, 12.0f);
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
            const auto hit = GetPhysicsSimulation().Raycast(ray, 12.0f);
            REQUIRE(hit.has_value());
            CHECK(hit->Distance == Catch::Approx(0.0f));
            GetSceneManager().UnloadCurrentScene();
        });

        fixture.WaitForNextFrames(2);
        fixture.OnEngineThread([&] { CHECK_FALSE(GetPhysicsSimulation().Raycast(ray, 12.0f).has_value()); });
        fixture.Stop();
    }, 35000, 1536);
}

TEST_CASE("Collider sync preserves shape precedence and retires bodies when all colliders are disabled", "[native][physics-service][physics-sync][engine-integration][isolated]")
{
    Isolated([]
    {
        NativeEngineFixture fixture(rei::internal::engine::PlayMode, "collider-precedence", PrepareBoxScene);
        fixture.Start();

        const math::Ray boxRay{{}, {1, 0, 0}};
        const math::Ray sphereRay{{0, 3, 0}, {1, 0, 0}};
        BodyHandle previousBody{};
        const auto checkCollider = [&](const math::Ray& hitRay, const math::Ray& missRay)
        {
            fixture.WaitForNextFrames(2);
            fixture.OnEngineThread([&]
            {
                auto& physics = GetPhysicsSimulation();
                const auto hit = physics.Raycast(hitRay, 12.0f);
                REQUIRE(hit.has_value());
                CHECK(hit->Entity == GetEntityManager().GetBySceneId(8));
                CHECK_FALSE(physics.Raycast(missRay, 12.0f).has_value());
                if (previousBody != BodyHandle{})
                {
                    CHECK(hit->Body != previousBody);
                    CHECK_FALSE(physics.GetBodyTransform(previousBody).has_value());
                }
                previousBody = hit->Body;
            });
        };

        fixture.OnEngineThread([]
        {
            auto& manager = GetEntityManager();
            auto& sphere = manager.AddBehaviour<SphereCollider>(manager.GetBySceneId(8));
            REQUIRE(sphere.SetBounds({0, 3, 0}, 0.5f));
        });
        checkCollider(boxRay, sphereRay);

        fixture.OnEngineThread([]
        {
            ECS_WORLD(GetInternalWorld());
            GET(GetEntityManager().GetBySceneId(8), BoxCollider).Disable();
        });
        checkCollider(sphereRay, boxRay);

        fixture.OnEngineThread([]
        {
            ECS_WORLD(GetInternalWorld());
            GET(GetEntityManager().GetBySceneId(8), SphereCollider).Disable();
        });
        fixture.WaitForNextFrames(2);
        fixture.OnEngineThread([&]
        {
            auto& physics = GetPhysicsSimulation();
            CHECK_FALSE(physics.GetBodyTransform(previousBody).has_value());
            CHECK_FALSE(physics.Raycast(sphereRay, 12.0f).has_value());

            ECS_WORLD(GetInternalWorld());
            const auto entity = GetEntityManager().GetBySceneId(8);
            GET(entity, SphereCollider).Enable();
            GET(entity, BoxCollider).Enable();
        });
        checkCollider(boxRay, sphereRay);
        fixture.Stop();
    }, 35000, 1536);
}
