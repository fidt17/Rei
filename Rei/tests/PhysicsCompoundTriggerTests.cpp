#include "pch.h"
#include "catch_amalgamated.hpp"
#include "Modules/Physics/PhysicsService.h"

using namespace rei;
using namespace rei::physics;

TEST_CASE("Attached trigger follows a moving compound without exerting contact forces", "[native][physics-service][physics-compound]")
{
    PhysicsService physics({.Gravity = {}});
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
    PhysicsService physics({.Gravity = {}});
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
