#include "pch.h"
#include "support/PhysicsCompoundLifecycleScene.h"

#include <glm/gtc/constants.hpp>

#include "Modules/Components/ActiveTag.h"
#include "Modules/Physics/PhysicsSimulation.h"
#include "rei_behaviours/physics/BoxCollider.h"
#include "rei_behaviours/physics/PhysicsBody.h"
#include "rei_behaviours/transformation/Transform.h"

using namespace rei;
using namespace rei::physics;
using namespace rei::tests;
using rei::physics::internal::GetPhysicsSimulation;
using rei::physics::internal::SimulationCastHit;

TEST_CASE("Compound collider lifecycle keeps live query identities and follows kinematic transforms", "[native][physics-compound][engine-integration][isolated]")
{
    Isolated([]
    {
        using namespace compound_lifecycle;
        std::vector<ecs::Entity> entered, exited;

        NativeEngineFixture engine(rei::internal::engine::PlayMode, "compound-lifecycle", PrepareScene);
        engine.BeforeStartAction = []
        {
            REQUIRE(GetPhysicsSimulation().Configure({.Gravity = {}}, R"({"layers":[],"disabled":[]})"));
        };
        std::vector<std::string> startupLogs;
        engine.App->StartAction = [&] { startupLogs = common::logging::GetRecentLogEntriesSnapshot(); };
        engine.Start();

        const auto waitUntil = [&](const std::string_view stage, const auto& check)
        {
            INFO(stage);
            bool passed = false;
            const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(3);
            do
            {
                engine.WaitForNextFrames(3);
                engine.OnEngineThread([&] { passed = check(); });
            } while (!passed && std::chrono::steady_clock::now() < deadline);
            if (!passed)
            {
                for (const auto& entry : startupLogs)
                    if (entry.find("ERROR") != std::string::npos) UNSCOPED_INFO(entry);
                std::vector<std::pair<i32, i32>> resolved;
                size_t enterCount = 0, exitCount = 0;
                engine.OnEngineThread([&]
                {
                    enterCount = entered.size();
                    exitCount = exited.size();
                    for (const auto id : {FIRST, SECOND, SOLID, KINEMATIC_SOLID, SENSOR, JOINT, FIRST_TARGET, SECOND_TARGET})
                        resolved.emplace_back(id, GetEntityManager().GetBySceneId(id).Id);
                });
                UNSCOPED_INFO("Enter events: " << enterCount << ", exit events: " << exitCount);
                for (const auto& [id, value] : resolved) UNSCOPED_INFO("Scene entity " << id << " resolved to " << value);
            }
            REQUIRE(passed);
        };

        const auto entity = [](const i32 id) { return GetEntityManager().GetBySceneId(id); };
        const auto find = [](const ecs::Entity target) -> std::optional<SimulationCastHit>
        {
            ECS_WORLD(GetInternalWorld());
            if (!IS_ALIVE(target)) return {};
            const auto position = GET(target, Transform).GetWorldPosition();
            const auto hits = GetPhysicsSimulation().RaycastAll({position + math::Vector3{0, 0, -3}, {0, 0, 1}}, 6);
            for (const auto& hit : hits)
                if (hit.Entity == target) return hit;
            return {};
        };

        waitUntil("load initial colliders", [&] { return find(entity(SOLID)) && find(entity(KINEMATIC_SOLID)) && find(entity(SENSOR)); });
        engine.OnEngineThread([&]
        {
            ECS_WORLD(GetInternalWorld());
            auto& sensor = GET(entity(SENSOR), BoxCollider);
            sensor.TriggerEnteredEvent.append([&](const auto hit) { entered.push_back(hit); });
            GET(entity(FIRST_TARGET), BoxCollider).TriggerExitedEvent.append([&](const auto hit) { exited.push_back(hit); });
            GET(entity(SECOND_TARGET), BoxCollider).TriggerExitedEvent.append([&](const auto hit) { exited.push_back(hit); });
            GET(entity(FIRST_TARGET), Transform).SetWorldPosition({2, 6, 0});
        });
        waitUntil("first trigger enters", [&] { return entered == std::vector{entity(FIRST_TARGET)}; });
        BodyHandle first, second;
        ecs::Entity added = ecs::NULL_ENTITY;
        engine.OnEngineThread([&]
        {
            ECS_WORLD(GetInternalWorld());
            first = find(entity(SOLID))->Body;
            second = find(entity(KINEMATIC_SOLID))->Body;
            CHECK(first != second);
            REQUIRE(GET(entity(FIRST), PhysicsBody).ApplyImpulse({0, 0, 2}));
            GET(entity(SENSOR), BoxCollider).Disable();

            added = GetEntityManager().CreateNewEntity("Added in Play");
            GET(added, ActiveTag);
            GET(added, Transform).SetParent(entity(FIRST));
            GET(added, Transform).SetLocalPosition({0, 2, 0});
            GetEntityManager().AddBehaviour(added, BOX, {});
        });
        waitUntil("add solid and disable sensor", [&] { return find(added) && !find(entity(SENSOR)) && exited == std::vector{entity(SENSOR)}; });
        engine.OnEngineThread([&]
        {
            ECS_WORLD(GetInternalWorld());
            CHECK(find(added)->Body == first);
            const auto velocity = GetPhysicsSimulation().GetBodyVelocity(first);
            REQUIRE(velocity);
            CHECK(velocity->Linear.z == Catch::Approx(1.0f).margin(0.08f));
            GET(added, Transform).SetParent(entity(SECOND));
            GET(added, Transform).SetLocalPosition({0, 2, 0});
            auto& sensor = GET(entity(SENSOR), BoxCollider);
            sensor.Enable();
            GET(entity(SENSOR), Transform).SetParent(entity(JOINT));
            GET(entity(SENSOR), Transform).SetLocalPosition({2, 0, 0});
            GET(entity(JOINT), Transform).SetLocalScale({2, 1, 1});
            const auto turn = glm::angleAxis(glm::half_pi<f32>(), glm::vec3(0, 1, 0));
            REQUIRE(GET(entity(SECOND), Transform).SetWorldPositionAndRotation({18, 6, 0}, turn));
        });

        waitUntil("reparent and move nested colliders", [&]
        {
            const auto hit = find(entity(SENSOR));
            const auto part = find(added);
            return hit && part && part->Body == second && hit->Position.x > 17.0f && hit->Position.z < -4.6f &&
                entered == std::vector{entity(FIRST_TARGET), entity(SECOND_TARGET)};
        });
        engine.OnEngineThread([&]
        {
            ECS_WORLD(GetInternalWorld());
            CHECK(find(entity(SOLID))->Body == first);
            CHECK(find(entity(KINEMATIC_SOLID))->Body == second);
            GetEntityManager().DeleteBehaviour(added, BOX);
        });
        waitUntil("delete added solid", [&] { return !find(added); });
        engine.OnEngineThread([&]
        {
            CHECK(find(entity(KINEMATIC_SOLID))->Body == second);
            GetEntityManager().DeleteBehaviour(entity(KINEMATIC_SOLID), BOX);
        });
        waitUntil("remove last kinematic solid", [&]
        {
            return GetPhysicsSimulation().GetBodyTransform(second).has_value() && !find(entity(KINEMATIC_SOLID)) && find(entity(SENSOR)).has_value() &&
                exited == std::vector{entity(SENSOR)};
        });
        engine.OnEngineThread([&]
        {
            ECS_WORLD(GetInternalWorld());
            GET(entity(SECOND), Transform).SetWorldPosition({20, 6, 0});
        });
        waitUntil("move kinematic body with only a sensor", [&]
        {
            const auto pose = GetPhysicsSimulation().GetBodyTransform(second);
            const auto hit = find(entity(SENSOR));
            return pose && pose->Position.x > 19.9f && hit && hit->Position.x > 19.9f &&
                exited == std::vector{entity(SENSOR), entity(SENSOR)};
        });
        engine.OnEngineThread([&]
        {
            ECS_WORLD(GetInternalWorld());
            auto& transform = GET(entity(SENSOR), Transform);
            transform.SetParent(entity(FIRST));
            transform.SetLocalPosition({2, 0, 0});
            GET(entity(FIRST_TARGET), Transform).SetWorldPosition(transform.GetWorldPosition());
        });
        waitUntil("attach sensor back to first body", [&]
        {
            return !GetPhysicsSimulation().GetBodyTransform(second) && entered.size() == 3 && entered.back() == entity(FIRST_TARGET);
        });
        engine.OnEngineThread([&] { GetEntityManager().DeleteBehaviour(entity(SENSOR), BOX); });
        waitUntil("delete active sensor", [&] { return !find(entity(SENSOR)) && exited.size() == 3 && exited.back() == entity(SENSOR); });
        engine.OnEngineThread([&]
        {
            CHECK(find(entity(SOLID))->Body == first);
            GetEntityManager().DeleteBehaviour(entity(SOLID), BOX);
        });
        waitUntil("remove last dynamic solid", [&] { return !GetPhysicsSimulation().GetBodyTransform(first); });
        engine.Stop();
    }, 35000, 1536);
}
