#include "pch.h"
#include "support/PhysicsSceneTestSupport.h"

#include <chrono>

#include "Modules/Physics/PhysicsSimulation.h"
#include "rei_behaviours/physics/BoxCollider.h"
#include "rei_behaviours/physics/PhysicsBody.h"

using namespace rei;
using namespace rei::physics;
using namespace rei::tests;
using rei::physics::internal::GetPhysicsSimulation;
using rei::physics::internal::PhysicsSimulation;

TEST_CASE("Attached trigger follows a moving compound without exerting contact forces", "[native][physics-service][physics-compound]")
{
    PhysicsSimulation physics({.Gravity = {}});
    constexpr glm::quat rotation{1, 0, 0, 0};
    const BoxShape box{{0.4f, 0.4f, 0.4f}, {}};
    const auto carrier = physics.AddBody({}, CompoundShape{{{box, {-1, 0, 0}, rotation, 1}}}, BodyMotion::Dynamic);
    const auto trigger = physics.AddBody({}, box, BodyMotion::Static, {}, 0, {}, true);
    const auto gate = physics.AddBody({.Position = {1, 0, 2}},
        CompoundShape{{{box, {}, rotation, 2}, {box, {2, 0, 0}, rotation, 3}}}, BodyMotion::Static);
    const auto stop = physics.AddBox({.Position = {-1, 0, 4}}, box.HalfExtents, BodyMotion::Static);
    REQUIRE(carrier != BodyHandle{});
    REQUIRE(trigger != BodyHandle{});
    REQUIRE(gate != BodyHandle{});
    REQUIRE(stop != BodyHandle{});
    CHECK_FALSE(physics.SetTriggerAttachment(trigger, trigger));
    REQUIRE(physics.SetTriggerAttachment(trigger, carrier, {.Position = {1, 0, 0}}));

    REQUIRE(physics.SetBodyVelocity(carrier, {.Linear = {0, 0, 4}}));
    std::vector<ColliderEvent> events;
    for (i32 step = 0; step < 62; ++step)
    {
        REQUIRE(physics.Step(1.f / 60));
        auto pending = physics.DrainColliderEvents();
        events.insert(events.end(), pending.begin(), pending.end());
    }

    const auto gateEvent = [&](const ColliderEvent& event)
    {
        return event.Kind == ColliderEventKind::Trigger && event.First == trigger && event.Second == gate &&
            event.FirstShape == 0 && event.SecondShape == 2;
    };
    const auto stopContact = [&](const ColliderEvent& event)
    {
        return event.Kind == ColliderEventKind::Collision && event.First == carrier && event.Second == stop &&
            event.FirstShape == 1 && event.Entered;
    };
    REQUIRE(events.size() == 3);
    CHECK(gateEvent(events[0]));
    CHECK(events[0].Entered);
    CHECK(gateEvent(events[1]));
    CHECK_FALSE(events[1].Entered);
    CHECK(stopContact(events[2]));

    const auto carrierPose = physics.GetBodyTransform(carrier);
    const auto sensorPose = physics.GetBodyTransform(trigger);
    const auto velocity = physics.GetBodyVelocity(carrier);
    REQUIRE(carrierPose);
    REQUIRE(sensorPose);
    REQUIRE(velocity);
    CHECK(carrierPose->Position.z == Catch::Approx(3.2f).margin(0.08f));
    CHECK(sensorPose->Position.z == Catch::Approx(carrierPose->Position.z).margin(0.006f));
    CHECK(sensorPose->Position.x - carrierPose->Position.x == Catch::Approx(1).margin(0.02f));
    CHECK(velocity->Linear.z < 0.2f);
}

TEST_CASE("Attached triggers ignore their carrier and sibling sensors", "[native][physics-service][physics-compound]")
{
    PhysicsSimulation physics({.Gravity = {}});
    const BoxShape box{{0.5f, 0.5f, 0.5f}, {}};
    const auto carrier = physics.AddBody({}, box, BodyMotion::Dynamic);
    const auto first = physics.AddBody({}, box, BodyMotion::Static, {}, 0, {}, true);
    const auto second = physics.AddBody({}, box, BodyMotion::Static, {}, 0, {}, true);
    REQUIRE(carrier != BodyHandle{});
    REQUIRE(first != BodyHandle{});
    REQUIRE(second != BodyHandle{});
    REQUIRE(physics.SetTriggerAttachment(first, carrier, {.Position = {0.25f, 0, 0}}));
    REQUIRE(physics.SetTriggerAttachment(second, carrier, {.Position = {0.5f, 0, 0}}));
    REQUIRE(physics.Step(1.f / 60));
    CHECK(physics.DrainColliderEvents().empty());

    REQUIRE(physics.SetTriggerAttachment(second, {}));
    REQUIRE(physics.SetBodyTransform(second, {.Position = {1.1f, 0, 0}}));
    REQUIRE(physics.Step(1.f / 60));
    const auto events = physics.DrainColliderEvents();
    REQUIRE(events.size() == 1);
    CHECK(events[0].Kind == ColliderEventKind::Trigger);
    CHECK(events[0].First == first);
    CHECK(events[0].Second == second);
    CHECK(events[0].Entered);
}

TEST_CASE("A root box can give way to its first child trigger in one frame", "[native][physics-compound][engine-integration][isolated]")
{
    Isolated([]
    {
        constexpr i32 ROOT = 30, SENSOR = 31, GATE = 32;
        const auto entity = [](const i32 id) { return GetEntityManager().GetBySceneId(id); };
        std::vector<std::pair<ecs::Entity, bool>> events;
        NativeEngineFixture engine(rei::internal::engine::PlayMode, "root-box-to-trigger", [=](TemporaryDirectory& files)
        {
            const auto transform = [](const f32 x)
            {
                auto data = SerializedField("_position", VectorFields(x, 0, 0));
                data.update(SerializedField("_scale", VectorFields(1, 1, 1)));
                return data;
            };
            auto child = transform(2);
            child.update(SerializedField("_parent", ROOT));
            PrepareEngineResources(files, "root-box-to-trigger", nlohmann::json::array({
                SceneObject(ROOT, "Carrier", nlohmann::json::array({
                    SceneBehaviour(PROBE_TRANSFORM, transform(0)), SceneBehaviour(BOX_COLLIDER_ID),
                    SceneBehaviour(PHYSICS_BODY_ID, SerializedField("_linearDamping", 0.0f))
                })),
                SceneObject(SENSOR, "Child trigger", nlohmann::json::array({
                    SceneBehaviour(PROBE_TRANSFORM, child), SceneBehaviour(BOX_COLLIDER_ID, SerializedField("_isTrigger", true))
                })),
                SceneObject(GATE, "Gate", nlohmann::json::array({
                    SceneBehaviour(PROBE_TRANSFORM, transform(2.25f)),
                    SceneBehaviour(BOX_COLLIDER_ID)
                }))
            }));
        });
        engine.BeforeStartAction = [] { REQUIRE(GetPhysicsSimulation().Configure({.Gravity = {}}, "")); };
        engine.App->StartAction = [&]
        {
            ECS_WORLD(GetInternalWorld());
            GET(entity(SENSOR), BoxCollider).Disable();
        };
        engine.Start();
        engine.WaitForNextFrames(3);

        BodyHandle carrier;
        engine.OnEngineThread([&]
        {
            ECS_WORLD(GetInternalWorld());
            const auto hit = GetPhysicsSimulation().Raycast({{0, -2, 0}, {0, 1, 0}}, 4);
            REQUIRE(hit);
            REQUIRE(hit->Entity == entity(ROOT));
            carrier = hit->Body;
            auto& sensor = GET(entity(SENSOR), BoxCollider);
            REQUIRE_FALSE(sensor.IsEnabled());
            sensor.TriggerEnteredEvent.append([&](const auto other) { events.emplace_back(other, true); });
            sensor.TriggerExitedEvent.append([&](const auto other) { events.emplace_back(other, false); });
            REQUIRE(GET(entity(ROOT), PhysicsBody).SetVelocity({.Linear = {0, 0, 0.25f}}));
            GET(entity(ROOT), BoxCollider).Disable();
            sensor.Enable();
        });

        const auto waitForEvents = [&](const std::size_t count)
        {
            const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(3);
            bool reached = false;
            do
            {
                engine.WaitForNextFrames(1);
                engine.OnEngineThread([&] { reached = events.size() >= count; });
            } while (!reached && std::chrono::steady_clock::now() < deadline);
            REQUIRE(reached);
        };
        waitForEvents(1);
        engine.OnEngineThread([&]
        {
            ECS_WORLD(GetInternalWorld());
            REQUIRE(GetPhysicsSimulation().GetDynamicBodyHandle(entity(ROOT)) == carrier);
            auto& body = GET(entity(ROOT), PhysicsBody);
            const auto velocity = body.GetVelocity();
            REQUIRE(velocity);
            CHECK(velocity->Linear.z == Catch::Approx(0.25f));
            REQUIRE(body.SetVelocity({.Linear = {0, 0, 4}}));
        });
        waitForEvents(2);
        engine.OnEngineThread([&]
        {
            auto& physics = GetPhysicsSimulation();
            const std::vector expected{std::pair{entity(GATE), true}, std::pair{entity(GATE), false}};
            CHECK(events == expected);
            const auto pose = physics.GetBodyTransform(carrier);
            REQUIRE(pose);
            CHECK_FALSE(physics.Raycast({pose->Position + math::Vector3{0, -2, 0}, {0, 1, 0}}, 4));
            const auto hit = physics.Raycast({pose->Position + math::Vector3{2, -2, 0}, {0, 1, 0}}, 4);
            REQUIRE(hit);
            CHECK(hit->Entity == entity(SENSOR));
        });
        engine.Stop();
    }, 35000, 1536);
}
