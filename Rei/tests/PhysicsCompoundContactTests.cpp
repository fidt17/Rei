#include "pch.h"
#include "support/NativeEngineFixture.h"
#include "Modules/Physics/PhysicsSimulation.h"
#include "rei_behaviours/physics/BoxCollider.h"
#include "rei_behaviours/physics/PhysicsBody.h"
#include "rei_behaviours/transformation/Transform.h"

using namespace rei;
using namespace rei::physics;
using namespace rei::tests;
using rei::physics::internal::PhysicsSimulation;

TEST_CASE("Compound contact pairs survive reordering and end separately on child removal", "[native][physics-service][physics-compound]")
{
    PhysicsSimulation physics;
    constexpr glm::quat rotation{1, 0, 0, 0};
    const CompoundChild left{BoxShape{{0.5f, 0.5f, 1}, {}}, {-0.75f, -0.5f, 0}, rotation, 11};
    const CompoundChild right{BoxShape{{0.5f, 0.5f, 1}, {}}, {0.75f, -0.5f, 0}, rotation, 22};
    const CompoundChild plate{BoxShape{{1.5f, 0.5f, 1}, {}}, {}, rotation, 33};
    const auto compound = physics.AddBody({}, CompoundShape{{left, right}}, BodyMotion::Static);
    const auto platform = physics.AddBody({.Position = {0, 1, 0}}, CompoundShape{{plate}}, BodyMotion::Dynamic);
    REQUIRE(compound != BodyHandle{});
    REQUIRE(platform != BodyHandle{});

    auto& context = physics.GetSyncContext();
    const ecs::Entity root{10, 1}, leftEntity{11, 1}, rightEntity{12, 1}, platformEntity{13, 1};
    context.RegisterCompound(compound, root, {{left.Id, {leftEntity, 7312}}, {right.Id, {rightEntity, 7312}}});
    context.RegisterCompound(platform, platformEntity, {{plate.Id, {platformEntity, 7312}}});
    CHECK_FALSE(physics.SetBodyShape(compound, CompoundShape{{left, left}}));

    const auto step = [&] { REQUIRE(physics.Step(1.0f / 60.0f)); };
    for (i32 i = 0; i < 180; ++i) step();
    const auto enter = physics.DrainColliderEvents();
    REQUIRE(enter.size() == 2);
    for (const auto& event : enter)
    {
        CHECK(event.Kind == ColliderEventKind::Collision);
        CHECK(event.Entered);
        CHECK(event.First == compound);
        CHECK(event.Second == platform);
        CHECK(event.SecondShape == plate.Id);
    }
    CHECK_THAT((std::vector{enter[0].FirstShape, enter[1].FirstShape}),
        Catch::Matchers::UnorderedEquals(std::vector{left.Id, right.Id}));

    REQUIRE(physics.SetBodyShape(compound, CompoundShape{{right, left}}));
    step();
    CHECK(physics.DrainColliderEvents().empty());

    REQUIRE(physics.SetBodyShape(compound, CompoundShape{{right}}));
    context.RegisterCompound(compound, root, {{right.Id, {rightEntity, 7312}}});
    const auto exit = physics.DrainColliderEvents();
    REQUIRE(exit.size() == 1);
    CHECK_FALSE(exit[0].Entered);
    CHECK(exit[0].FirstShape == left.Id);
    const auto removed = context.GetColliderOwner(exit[0].First, exit[0].FirstShape);
    CHECK(removed.Entity == leftEntity);
    CHECK(removed.Removed);
    CHECK(context.GetColliderOwner(compound, right.Id).Entity == rightEntity);
    context.ClearRetiredColliders();
    CHECK(context.GetColliderOwner(compound, left.Id).Entity == ecs::NULL_ENTITY);

    step();
    CHECK(physics.DrainColliderEvents().empty());
    REQUIRE(physics.RemoveBody(compound));
    const auto remainingExit = physics.DrainColliderEvents();
    REQUIRE(remainingExit.size() == 1);
    CHECK_FALSE(remainingExit[0].Entered);
    CHECK(remainingExit[0].FirstShape == right.Id);
    CHECK(context.GetColliderOwner(compound, right.Id).Removed);
}

TEST_CASE("Child Colliders receive Enter and Exit with the actual other entity", "[native][physics-compound][engine-integration][isolated]")
{
    Isolated([]
    {
        constexpr i32 ROOT = 30;
        constexpr i32 LEFT = 31;
        constexpr i32 RIGHT = 32;
        constexpr i32 PLATE = 33;
        constexpr i32 BOX = 7312;
        constexpr i32 BODY = 7313;
        const auto vector = [](const f32 x, const f32 y, const f32 z)
        {
            return nlohmann::json{{"x", {{"Value", x}}}, {"y", {{"Value", y}}}, {"z", {{"Value", z}}}};
        };
        using Event = std::pair<ecs::Entity, ecs::Entity>;
        std::vector<Event> enters, exits;
        NativeEngineFixture engine(rei::internal::engine::PlayMode, "compound-contacts", [&](TemporaryDirectory& files)
        {
            const auto transform = [&](const math::Vector3& position, const math::Vector3& scale)
            {
                auto data = SerializedField("_position", vector(position.x, position.y, position.z));
                data.update(SerializedField("_scale", vector(scale.x, scale.y, scale.z)));
                return data;
            };
            const auto child = [&](const i32 id, const f32 x)
            {
                auto data = transform({x, -0.5f, 0}, {1, 1, 2});
                data.update(SerializedField("_parent", ROOT));
                return SceneObject(id, "Child", nlohmann::json::array({SceneBehaviour(PROBE_TRANSFORM, data), SceneBehaviour(BOX)}));
            };
            PrepareEngineResources(files, "compound-contacts", nlohmann::json::array({
                SceneObject(ROOT, "Compound", nlohmann::json::array({
                    SceneBehaviour(PROBE_TRANSFORM, transform({}, {1, 1, 1})),
                    SceneBehaviour(BODY, SerializedField("_motion", static_cast<i32>(BodyMotion::Static)))
                })),
                child(LEFT, -0.75f), child(RIGHT, 0.75f),
                SceneObject(PLATE, "Plate", nlohmann::json::array({
                    SceneBehaviour(PROBE_TRANSFORM, transform({0, 3, 0}, {3, 1, 2})), SceneBehaviour(BOX), SceneBehaviour(BODY)
                }))
            }));
        });

        engine.Start();
        engine.OnEngineThread([&]
        {
            ECS_WORLD(GetInternalWorld());
            auto& entities = GetEntityManager();
            for (const auto id : {LEFT, RIGHT, PLATE})
            {
                const auto entity = entities.GetBySceneId(id);
                auto& collider = GET(entity, BoxCollider);
                collider.CollisionEnteredEvent.append([&, entity](const ecs::Entity other) { enters.emplace_back(entity, other); });
                collider.CollisionExitedEvent.append([&, entity](const ecs::Entity other) { exits.emplace_back(entity, other); });
            }
        });

        const auto waitUntil = [&](auto predicate)
        {
            const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(4);
            bool ready = false;
            do
            {
                engine.WaitForNextFrames(3);
                engine.OnEngineThread([&] { ready = predicate(); });
            } while (!ready && std::chrono::steady_clock::now() < deadline);
            REQUIRE(ready);
        };

        const auto expected = []
        {
            auto& entities = GetEntityManager();
            const auto left = entities.GetBySceneId(LEFT);
            const auto right = entities.GetBySceneId(RIGHT);
            const auto plate = entities.GetBySceneId(PLATE);
            return std::vector<Event>{{left, plate}, {right, plate}, {plate, left}, {plate, right}};
        };
        waitUntil([&] { return enters.size() >= 4; });
        engine.OnEngineThread([&]
        {
            const auto expectedEvents = expected();
            CHECK_THAT(enters, Catch::Matchers::UnorderedEquals(expectedEvents));
            CHECK(exits.empty());
            ECS_WORLD(GetInternalWorld());
            GET(GetEntityManager().GetBySceneId(PLATE), Transform).SetWorldPosition({0, 5, 0});
        });
        waitUntil([&] { return exits.size() >= 4; });
        engine.OnEngineThread([&]
        {
            const auto expectedEvents = expected();
            CHECK_THAT(exits, Catch::Matchers::UnorderedEquals(expectedEvents));
        });
        engine.Stop();
    }, 35000, 1536);
}
