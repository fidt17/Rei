#include "pch.h"
#include "Modules/Physics/PhysicsService.h"
#include "support/PhysicsGizmoTestSupport.h"
#include "support/PhysicsSceneTestSupport.h"
#include "Engine/Services.h"
#include "Modules/Editor/Actions/EditorActionStore.h"
#include "Modules/Editor/Components/SelectedTag.h"
#include "rei_behaviours/physics/CapsuleCollider.h"
#include "rei_behaviours/transformation/Transform.h"
#include "Api/EditorApi.h"
#include "Api/ViewportInputApi.h"
#include "Modules/Editor/TransformationControls/TransformationControl.h"

using namespace rei;
using namespace rei::physics;
using namespace rei::tests;

TEST_CASE("Capsule viewport handles independently resize radius and height", "[native][capsule-edit][physics-gizmos][engine-integration][gl][isolated]")
{
    Isolated([]
    {
        NativeEngineFixture engine(rei::internal::engine::EditorMode, "capsule handles", PrepareRenderResources, true);
        engine.WindowSettings = {"Capsule edit", 720, 480, true, false, false};
        engine.Start();

        ecs::Entity entity = ecs::NULL_ENTITY;
        const math::Vector3 origin{0, 0, 5};
        const math::Vector3 center{0.15f, -0.1f, 0.12f};
        const math::Vector3 scale{1.5f, 1.2f, 0.8f};
        const auto rotation = glm::angleAxis(0.29f, glm::vec3(0, 0, 1));
        const auto right = math::Vector3::Right().Rotate(rotation);
        const auto up = math::Vector3::Up().Rotate(rotation);
        const auto worldCenter = origin + (center * scale).Rotate(rotation);
        constexpr f32 INITIAL_RADIUS = 0.45f;
        constexpr f32 INITIAL_HEIGHT = 2.2f;
        constexpr f32 GROWN_RADIUS = 0.65f;
        constexpr f32 GROWN_HEIGHT = 3.0f;
        std::vector<u64> actions;
        engine.OnEngineThread([&]
        {
            GetEditorEventsRelay().EditorActionRecordedEvent.append([&](const u64 id) { actions.push_back(id); });
            GetEditorEventsRelay().GridRenderSettingsReceivedEvent(render::GridRenderSettings{false, false, false, 0});
            CreateCamera();
            entity = CreateEntity("capsule for editing");
            ECS_WORLD(GetInternalWorld());
            auto& transform = GET(entity, Transform);
            transform.SetLocalPosition(origin);
            transform.SetLocalScale(scale);
            transform.SetRotation(rotation);
            GetEntityManager().AddBehaviour(entity, CAPSULE_COLLIDER_ID, {});
            REQUIRE(GET(entity, CapsuleCollider).SetBounds(center, INITIAL_RADIUS, INITIAL_HEIGHT));
            GET(entity, editor::SelectedTag);
            Refresh();
        });
        engine.WaitForNextFrames();
        const auto selected = Capture(engine);
        ChangeTransformationMode(editor::EditCapsuleCollider, false);
        engine.WaitForNextFrames();

        const auto move = [](const math::Vector3& point) { return nlohmann::json{{"type", "move"}, {"x", point.x}, {"y", point.y}}; };
        const auto drag = [&](const math::Vector3& start, const math::Vector3& end)
        {
            math::Vector3 from, to;
            engine.OnEngineThread([&]
            {
                const auto camera = render::Camera::GetMainCamera();
                REQUIRE_FALSE(camera.IsNull());
                from = camera.Get().WorldToScreenPosition(start);
                to = camera.Get().WorldToScreenPosition(end);
            });
            const auto events = nlohmann::json::array({move(from), {{"type", "button_down"}}, move(to), {{"type", "button_up"}}});
            REQUIRE(SimulateEditorInput(events.dump().c_str()) == 1);
            engine.WaitForNextFrames();
        };
        const auto checkBounds = [&](const f32 radius, const f32 height)
        {
            ECS_WORLD(GetInternalWorld());
            const auto& capsule = GET(entity, CapsuleCollider);
            CHECK(capsule.GetRadius() == Catch::Approx(radius).margin(0.01f));
            CHECK(capsule.GetHeight() == Catch::Approx(height).margin(0.01f));
            CHECK(glm::vec3(capsule.GetCenter()) == glm::vec3(center));
            const auto data = GetEntityManager().GetBehaviourRegistry().GetBehaviourData(entity, CAPSULE_COLLIDER_ID);
            CHECK(data.at("_radius").get<f32>() == Catch::Approx(radius).margin(0.01f));
            CHECK(data.at("_height").get<f32>() == Catch::Approx(height).margin(0.01f));
            const auto checkHit = [&](const math::Vector3& axis, const f32 extent)
            {
                const auto hit = GetPhysics().Raycast({worldCenter + axis * 5, -axis}, 10);
                REQUIRE(hit.has_value());
                CHECK(hit->Entity == entity);
                CHECK(hit->Distance == Catch::Approx(5.0f - extent).margin(0.03f));
            };
            checkHit(right, radius * scale.x);
            checkHit(up, (height * 0.5f - radius) * scale.y + radius * scale.x);
        };

        const auto editing = Capture(engine);
        CHECK(editing->Pixels != selected->Pixels);
        SaveCapture("capsule-selected.ppm", *selected);
        SaveCapture("capsule-editing.ppm", *editing);
        drag(worldCenter + right * (INITIAL_RADIUS * scale.x), worldCenter + right * (GROWN_RADIUS * scale.x));
        engine.OnEngineThread([&] { checkBounds(GROWN_RADIUS, INITIAL_HEIGHT); REQUIRE(actions.size() == 1); });

        const auto tip = worldCenter + up * ((INITIAL_HEIGHT * 0.5f - GROWN_RADIUS) * scale.y + GROWN_RADIUS * scale.x);
        drag(tip, tip + up * ((GROWN_HEIGHT - INITIAL_HEIGHT) * 0.5f * scale.y));
        engine.OnEngineThread([&]
        {
            checkBounds(GROWN_RADIUS, GROWN_HEIGHT);
            REQUIRE(actions.size() == 2);
            CHECK(GetEngine().GetEditorActions().Undo(actions.back()) == editor::EditorActionReplayResult::Applied);
        });
        engine.WaitForNextFrames();
        engine.OnEngineThread([&]
        {
            checkBounds(GROWN_RADIUS, INITIAL_HEIGHT);
            CHECK(GetEngine().GetEditorActions().Redo(actions.back()) == editor::EditorActionReplayResult::Applied);
        });
        engine.WaitForNextFrames();
        engine.OnEngineThread([&] { checkBounds(GROWN_RADIUS, GROWN_HEIGHT); });
        SaveCapture("capsule-resized.ppm", *Capture(engine));
        engine.Stop();
    }, 35000, 1536);
}
