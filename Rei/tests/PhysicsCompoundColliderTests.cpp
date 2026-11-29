#include "pch.h"
#include "support/NativeEngineFixture.h"
#include "Modules/Physics/PhysicsSimulation.h"
#include "rei_behaviours/physics/PhysicsBody.h"
#include "rei_behaviours/transformation/Transform.h"

using namespace rei;
using namespace rei::physics;
using namespace rei::tests;
using rei::physics::internal::GetPhysicsSimulation;
using rei::physics::internal::PhysicsSimulation;

TEST_CASE("Mixed collider shapes preserve the gap, handle and velocity when membership changes", "[native][physics-service][physics-compound]")
{
    PhysicsSimulation physics({.Gravity = {}});
    constexpr glm::quat rotation{1, 0, 0, 0};
    const CompoundChild left{BoxShape{{0.4f, 0.4f, 0.4f}, {}}, {-1.4f, 0, 0}, rotation, 1};
    const CompoundChild right{SphereShape{0.4f, {0, 0, 0.25f}}, {1.4f, 0, 0}, rotation, 2};
    const CompoundChild top{CapsuleShape{0.2f, 0.4f, {}}, {0, 1, 0}, rotation, 3};
    const auto body = physics.AddBody({}, CompoundShape{{left, right, top}}, BodyMotion::Dynamic);
    REQUIRE(body != BodyHandle{});
    const ecs::Entity owner{40, 1}, leftEntity{41, 1}, rightEntity{42, 1}, topEntity{43, 1};
    physics.GetSyncContext().RegisterCompound(body, owner, {{1, {leftEntity}}, {2, {rightEntity}}, {3, {topEntity}}});

    const auto ray = [](const f32 x) { return math::Ray{{x, 0, -3}, {0, 0, 1}}; };
    CHECK_FALSE(physics.Raycast(ray(0), 6));
    const auto leftHit = physics.Raycast(ray(-1.4f), 6);
    const auto rightHit = physics.SphereCast(ray(1.4f), 0.1f, 6);
    REQUIRE(leftHit);
    REQUIRE(rightHit);
    CHECK(leftHit->Body == body);
    CHECK(rightHit->Body == body);
    CHECK(leftHit->Entity == leftEntity);
    CHECK(rightHit->Entity == rightEntity);
    const auto topHit = physics.Raycast({{0.15f, 1.35f, -3}, {0, 0, 1}}, 6);
    REQUIRE(topHit);
    CHECK(topHit->Body == body);
    CHECK(topHit->Entity == topEntity);

    REQUIRE(physics.SetBodyVelocity(body, {.Linear = {2, 0, 0}}));
    REQUIRE(physics.SetBodyShape(body, CompoundShape{{right}}));
    physics.GetSyncContext().RegisterCompound(body, owner, {{2, {rightEntity}}});
    const auto single = physics.Raycast(ray(1.4f), 6);
    REQUIRE(single);
    CHECK(single->Entity == rightEntity);
    CHECK_FALSE(physics.Raycast(ray(-1.4f), 6));
    const auto pose = physics.GetBodyTransform(body);
    const auto velocity = physics.GetBodyVelocity(body);
    REQUIRE(pose);
    REQUIRE(velocity);
    CHECK(pose->Position.x == Catch::Approx(0.0f).margin(0.001f));
    CHECK(velocity->Linear.x == Catch::Approx(2.0f));
}

static void CheckCompoundChildren(const i32 rightColliderId)
{
    Isolated([rightColliderId]
    {
        constexpr i32 ROOT = 30;
        constexpr i32 LEFT = 31;
        constexpr i32 RIGHT = 32;
        constexpr i32 BOX = 7312;
        constexpr i32 BODY = 7313;
        const auto vectorFields = [](const f32 x, const f32 y, const f32 z)
        {
            return nlohmann::json{{"x", {{"Value", x}}}, {"y", {{"Value", y}}}, {"z", {{"Value", z}}}};
        };
        NativeEngineFixture engine(rei::internal::engine::PlayMode, "compound-box", [&](TemporaryDirectory& files)
        {
            const auto rootTransform = SerializedField("_scale", vectorFields(1, 1, 1));
            const auto child = [&](const i32 id, const f32 x, const i32 colliderId)
            {
                auto data = rootTransform;
                data.update(SerializedField("_position", vectorFields(x, 0, 0)));
                data.update(SerializedField("_parent", ROOT));
                return SceneObject(id, "Compound child", nlohmann::json::array({
                    SceneBehaviour(PROBE_TRANSFORM, data), SceneBehaviour(colliderId)
                }));
            };
            PrepareEngineResources(files, "compound-box", nlohmann::json::array({
                SceneObject(ROOT, "Compound body", nlohmann::json::array({
                    SceneBehaviour(PROBE_TRANSFORM, rootTransform), SceneBehaviour(BODY)
                })),
                child(LEFT, -1.4f, BOX), child(RIGHT, 1.4f, rightColliderId)
            }));
        });
        engine.BeforeStartAction = []
        {
            REQUIRE(GetPhysicsSimulation().Configure({.Gravity = {}}, R"({"layers":[],"disabled":[]})"));
        };
        engine.Start();
        engine.WaitForNextFrames(3);
        BodyHandle body;
        engine.OnEngineThread([&]
        {
            auto& entities = GetEntityManager();
            const auto root = entities.GetBySceneId(ROOT);
            ECS_WORLD(GetInternalWorld());
            const auto ray = [](const f32 x) { return math::Ray{{x, 0, -3}, {0, 0, 1}}; };
            const auto left = GetPhysicsSimulation().Raycast(ray(-1.4f), 6);
            const auto right = GetPhysicsSimulation().Raycast(ray(1.4f), 6);
            REQUIRE(left);
            REQUIRE(right);
            CHECK(left->Entity == entities.GetBySceneId(LEFT));
            CHECK(right->Entity == entities.GetBySceneId(RIGHT));
            CHECK_FALSE(GetPhysicsSimulation().Raycast(ray(0), 6));
            body = GetPhysicsSimulation().GetSyncContext().GetDynamicHandle(root);
            CHECK(left->Body == body);
            CHECK(right->Body == body);
            const auto publicHit = GetPhysics().Raycast(ray(-1.4f), 6, {"Default"});
            REQUIRE(publicHit);
            CHECK(publicHit->Entity == left->Entity);
            CHECK(glm::vec3(publicHit->Position) == glm::vec3(left->Position));
            CHECK(glm::vec3(publicHit->Normal) == glm::vec3(left->Normal));
            CHECK(publicHit->Distance == left->Distance);
            CHECK(GetPhysics().RaycastAll(ray(-1.4f), 6, {"Default"}).size() == 1);
            CHECK_FALSE(GetPhysics().Raycast(ray(0), 6));
            const auto overlaps = GetPhysics().OverlapBox({-1.4f, 0, 0}, {0.2f, 0.2f, 0.2f}, glm::quat{1, 0, 0, 0}, {"Default"});
            REQUIRE(overlaps.size() == 1);
            CHECK(overlaps.front().Entity == left->Entity);
            REQUIRE(GET(root, PhysicsBody).ApplyImpulse({2, 0, 0}));
        });

        std::optional<BodyTransform> pose;
        const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(3);
        do
        {
            engine.WaitForNextFrames(3);
            engine.OnEngineThread([&] { pose = GetPhysicsSimulation().GetBodyTransform(body); });
        } while (pose && pose->Position.x < 0.35f && std::chrono::steady_clock::now() < deadline);
        REQUIRE(pose);
        REQUIRE(pose->Position.x >= 0.35f);

        engine.OnEngineThread([&]
        {
            auto& entities = GetEntityManager();
            ECS_WORLD(GetInternalWorld());
            const auto root = GET(entities.GetBySceneId(ROOT), Transform).GetWorldPosition();
            const auto left = GET(entities.GetBySceneId(LEFT), Transform).GetWorldPosition();
            const auto right = GET(entities.GetBySceneId(RIGHT), Transform).GetWorldPosition();
            CHECK(left.x - root.x == Catch::Approx(-1.4f).margin(0.015f));
            CHECK(right.x - root.x == Catch::Approx(1.4f).margin(0.015f));
            CHECK(right.x - left.x == Catch::Approx(2.8f).margin(0.015f));
            CHECK_FALSE(GetPhysicsSimulation().Raycast({root + math::Vector3{0, 0, -3}, {0, 0, 1}}, 6));
            GET(entities.GetBySceneId(LEFT), Transform).SetLocalPosition({-2.35f, 0, 0});
        });
        engine.WaitForNextFrames(3);
        engine.OnEngineThread([&]
        {
            auto& entities = GetEntityManager();
            ECS_WORLD(GetInternalWorld());
            const auto native = GetPhysicsSimulation().GetBodyTransform(body);
            REQUIRE(native);
            const auto edited = GetPhysicsSimulation().Raycast({native->Position + math::Vector3{-2.35f, 0, -3}, {0, 0, 1}}, 6);
            REQUIRE(edited);
            CHECK(edited->Entity == entities.GetBySceneId(LEFT));
            CHECK(edited->Body == body);
            CHECK_FALSE(GetPhysicsSimulation().Raycast({native->Position + math::Vector3{-1.4f, 0, -3}, {0, 0, 1}}, 6));
            const auto velocity = GetPhysicsSimulation().GetBodyVelocity(body);
            REQUIRE(velocity);
            CHECK(velocity->Linear.x > 1.0f);
        });
        engine.Stop();
    }, 35000, 1536);
}

TEST_CASE("One PhysicsBody impulse moves two child boxes while their gap stays open", "[native][physics-compound][engine-integration][isolated]")
{
    CheckCompoundChildren(7312);
}

TEST_CASE("One PhysicsBody impulse moves child box and capsule while their gap stays open", "[native][physics-compound][engine-integration][isolated]")
{
    CheckCompoundChildren(7315);
}
