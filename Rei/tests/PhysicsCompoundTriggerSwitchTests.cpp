#include "pch.h"
#include "support/NativeEngineFixture.h"

#include "Common/Time/TimeService.h"
#include "Modules/Physics/PhysicsSimulation.h"
#include "rei_behaviours/physics/BoxCollider.h"
#include "rei_behaviours/transformation/Transform.h"

using namespace rei;
using namespace rei::physics;
using namespace rei::tests;
using rei::physics::internal::GetPhysicsSimulation;

static void CheckCompoundTriggerSwitch(const bool settleBeforeSwitch)
{
    Isolated([settleBeforeSwitch]
    {
        constexpr i32 ROOT = 30, LEFT = 31, RIGHT = 32, LEFT_PROBE = 33, RIGHT_PROBE = 34;
        constexpr i32 BOX = 7312, BODY = 7313;
        enum class Event { CollisionEnter, CollisionExit, TriggerEnter, TriggerExit };
        std::vector<Event> leftEvents, rightEvents, targetEvents;

        NativeEngineFixture engine(rei::internal::engine::PlayMode, "toggle-compound-trigger", [&](TemporaryDirectory& files)
        {
            const auto vector = [](const math::Vector3& v)
            {
                return nlohmann::json{{"x", {{"Value", v.x}}}, {"y", {{"Value", v.y}}}, {"z", {{"Value", v.z}}}};
            };
            const auto transform = [&](const math::Vector3& position, const math::Vector3& scale)
            {
                auto data = SerializedField("_position", vector(position));
                data.update(SerializedField("_scale", vector(scale)));
                return data;
            };
            const auto child = [&](const i32 id, const f32 x)
            {
                auto data = transform({x, 0, 0}, {1, 1, 1});
                data.update(SerializedField("_parent", ROOT));
                return SceneObject(id, "Child", nlohmann::json::array({SceneBehaviour(PROBE_TRANSFORM, data), SceneBehaviour(BOX)}));
            };
            const auto probe = [&](const i32 id, const f32 x)
            {
                return SceneObject(id, "Probe", nlohmann::json::array({
                    SceneBehaviour(PROBE_TRANSFORM, transform({x, 3, 0}, {0.4f, 0.4f, 0.4f})), SceneBehaviour(BOX), SceneBehaviour(BODY)
                }));
            };
            PrepareEngineResources(files, "toggle-compound-trigger", nlohmann::json::array({
                SceneObject(ROOT, "Compound", nlohmann::json::array({
                    SceneBehaviour(PROBE_TRANSFORM, transform({}, {1, 1, 1})),
                    SceneBehaviour(BODY, SerializedField("_motion", static_cast<i32>(BodyMotion::Static)))
                })),
                child(LEFT, -1.25f), child(RIGHT, 1.25f), probe(LEFT_PROBE, -1.25f), probe(RIGHT_PROBE, 1.25f)
            }));
        });

        engine.Start();
        engine.OnEngineThread([&]
        {
            ECS_WORLD(GetInternalWorld());
            const auto subscribe = [&](const i32 id, const i32 otherId, std::vector<Event>& events)
            {
                auto& entities = GetEntityManager();
                const auto entity = entities.GetBySceneId(id);
                const auto expected = entities.GetBySceneId(otherId);
                const auto record = [&events, expected](const ecs::Entity other, const Event event)
                {
                    if (other == expected) events.push_back(event);
                };
                auto& collider = GET(entity, BoxCollider);
                collider.CollisionEnteredEvent.append([record](auto other) { record(other, Event::CollisionEnter); });
                collider.CollisionExitedEvent.append([record](auto other) { record(other, Event::CollisionExit); });
                collider.TriggerEnteredEvent.append([record](auto other) { record(other, Event::TriggerEnter); });
                collider.TriggerExitedEvent.append([record](auto other) { record(other, Event::TriggerExit); });
            };
            if (settleBeforeSwitch)
            {
                // The probe can fall into the sensor and go back to sleep on a lower support.
                const auto support = GetPhysicsSimulation().AddBox({.Position = {1.25f, -0.06f, 0}}, {0.5f, 0.5f, 0.5f}, BodyMotion::Static);
                REQUIRE(support != BodyHandle{});
            }
            subscribe(LEFT, LEFT_PROBE, leftEvents);
            subscribe(RIGHT, RIGHT_PROBE, rightEvents);
            subscribe(RIGHT_PROBE, RIGHT, targetEvents);
        });

        const auto waitFor = [&](const std::size_t count)
        {
            const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(4);
            bool ready = false;
            do
            {
                engine.WaitForNextFrames(1);
                engine.OnEngineThread([&] { ready = rightEvents.size() >= count && targetEvents.size() >= count && !leftEvents.empty(); });
            } while (!ready && std::chrono::steady_clock::now() < deadline);
            REQUIRE(ready);
        };
        const auto getBody = []
        {
            const auto hit = GetPhysicsSimulation().Raycast({{-1.25f, -2, 0}, {0, 1, 0}}, 2.0f);
            REQUIRE(hit);
            CHECK(hit->Entity == GetEntityManager().GetBySceneId(LEFT));
            return hit->Body;
        };

        const auto waitForRest = [&]
        {
            f64 settledAfter = 0;
            engine.OnEngineThread([&] { settledAfter = GetTime().GetElapsedSeconds() + 1.5; });
            const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(4);
            bool settled = false;
            do
            {
                engine.WaitForNextFrames(3);
                engine.OnEngineThread([&] { settled = GetTime().GetElapsedSeconds() >= settledAfter; });
            } while (!settled && std::chrono::steady_clock::now() < deadline);
            REQUIRE(settled);

            f32 height = 0;
            engine.OnEngineThread([&]
            {
                const auto probe = GetEntityManager().GetBySceneId(RIGHT_PROBE);
                const auto body = GetPhysicsSimulation().GetSyncContext().GetDynamicHandle(probe);
                const auto pose = GetPhysicsSimulation().GetBodyTransform(body);
                const auto velocity = GetPhysicsSimulation().GetBodyVelocity(body);
                REQUIRE(pose);
                REQUIRE(velocity);
                CHECK(velocity->Linear.y == 0.0f);
                height = pose->Position.y;
            });
            return height;
        };

        BodyHandle carrier;
        waitFor(1);
        const auto heightBeforeSwitch = settleBeforeSwitch ? waitForRest() : 0.0f;
        engine.OnEngineThread([&]
        {
            carrier = getBody();
            ECS_WORLD(GetInternalWorld());
            GET(GetEntityManager().GetBySceneId(RIGHT), BoxCollider).SetTrigger(true);
        });
        waitFor(3);
        const auto heightInTrigger = settleBeforeSwitch ? waitForRest() : 0.0f;
        if (settleBeforeSwitch) CHECK(heightInTrigger < heightBeforeSwitch);
        engine.OnEngineThread([&]
        {
            CHECK(getBody() == carrier);
            ECS_WORLD(GetInternalWorld());
            GET(GetEntityManager().GetBySceneId(RIGHT), BoxCollider).SetTrigger(false);
        });
        waitFor(5);
        engine.OnEngineThread([&]
        {
            const std::vector expected{Event::CollisionEnter, Event::CollisionExit, Event::TriggerEnter, Event::TriggerExit, Event::CollisionEnter};
            CHECK(rightEvents == expected);
            CHECK(targetEvents == expected);
            CHECK(leftEvents == std::vector{Event::CollisionEnter});
            CHECK(getBody() == carrier);
        });
        engine.Stop();
    }, 35000, 1536);
}

TEST_CASE("Switching a compound child trigger closes the old contact on both colliders", "[native][physics-compound][engine-integration][isolated]")
{
    CheckCompoundTriggerSwitch(false);
}

TEST_CASE("Switching a compound child trigger wakes the sleeping probe in both modes", "[native][physics-compound][engine-integration][isolated]")
{
    CheckCompoundTriggerSwitch(true);
}
