#include "pch.h"
#include "Modules/Physics/PhysicsService.h"
#include "support/NativeRenderPipelineFixture.h"
#include "support/PhysicsSceneTestSupport.h"
#include "Engine/Services.h"
#include "Modules/Editor/Actions/EditorActionStore.h"
#include "Modules/Editor/Components/SelectedTag.h"
#include "Modules/Editor/TransformationControls/TransformationControl.h"
#include "rei_behaviours/physics/BoxCollider.h"
#include "rei_behaviours/transformation/Transform.h"
#include "Api/EditorApi.h"
#include "Api/ViewportInputApi.h"
#include <cmath>

using namespace rei;
using namespace rei::physics;
using namespace rei::tests;

TEST_CASE("Box collider face drag updates raycasts and records one undo action",
    "[native][box-edit][physics-gizmos][engine-integration][gl][isolated]")
{
    Isolated([]
    {
        NativeEngineFixture engine(rei::internal::engine::EditorMode, "box face drag", PrepareRenderResources, true);
        engine.WindowSettings = {"Box edit", 720, 480, true, false, false};
        engine.Start();

        ecs::Entity entity = ecs::NULL_ENTITY;
        const math::Vector3 origin{0, 0, 5};
        const math::Vector3 scale{2.0f, 1.25f, 0.65f};
        const math::Vector3 center{0.2f, -0.1f, 0.15f};
        const math::Vector3 size{2.0f, 1.4f, 1.8f};
        const auto rotation = glm::angleAxis(0.36f, glm::vec3(0, 1, 0)) * glm::angleAxis(0.48f, glm::vec3(0, 0, 1));
        const auto right = math::Vector3(1, 0, 0).Rotate(rotation);
        const auto worldCenter = origin + (center * scale).Rotate(rotation);
        const auto fixedFace = worldCenter - right * (size.x * scale.x * 0.5f);
        const auto movingFace = worldCenter + right * (size.x * scale.x * 0.5f);
        const auto desiredFace = movingFace + right * 1.5f;
        math::Vector3 from, to;
        std::vector<u64> actions;
        engine.OnEngineThread([&]
        {
            GetEditorEventsRelay().EditorActionRecordedEvent.append([&](const u64 id) { actions.push_back(id); });
            GetEditorEventsRelay().GridRenderSettingsReceivedEvent(render::GridRenderSettings{false, false, false, 0});
            CreateCamera();
            entity = CreateEntity("box for editing");
            auto registry = GetInternalWorld()->GetRegistry();
            auto& transform = registry->Get<Transform>(entity);
            transform.SetLocalPosition(origin);
            transform.SetLocalScale(scale);
            transform.SetRotation(rotation);
            GetEntityManager().AddBehaviour(entity, BOX_COLLIDER_ID, {});
            REQUIRE(registry->Get<BoxCollider>(entity).SetBounds(center, size));
            registry->Get<editor::SelectedTag>(entity);
            Refresh();
        });
        engine.WaitForNextFrames();
        ChangeTransformationMode(editor::Movement, true);
        engine.WaitForNextFrames();
        const auto selectedFrame = Capture(engine);
        ChangeTransformationMode(editor::EditBoxCollider, false);
        engine.WaitForNextFrames();
        engine.OnEngineThread([&]
        {
            const auto camera = render::Camera::GetMainCamera();
            REQUIRE_FALSE(camera.IsNull());
            from = camera.Get().WorldToScreenPosition(movingFace);
            to = camera.Get().WorldToScreenPosition(desiredFace);
        });

        const auto frame = Capture(engine);
        const auto handle = Pixel(*frame, static_cast<i32>(std::round(from.x)), static_cast<i32>(std::round(from.y)));
        CHECK(handle[1] > handle[0] + 40);
        CHECK(handle[1] > handle[2] + 40);

        REQUIRE(frame->Pixels.size() == selectedFrame->Pixels.size());
        size_t brighterEdges = 0;
        for (size_t i = 0; i < frame->Pixels.size(); i += 4)
        {
            const auto* selected = selectedFrame->Pixels.data() + i;
            const auto* editing = frame->Pixels.data() + i;
            if (selected[1] > selected[0] + 40 && selected[1] > selected[2] + 40 && editing[1] > selected[1] + 10)
                ++brighterEdges;
        }
        CHECK(brighterEdges > 100);

        const auto move = [](const math::Vector3& point) { return nlohmann::json{{"type", "move"}, {"x", point.x}, {"y", point.y}}; };
        const nlohmann::json down{{"type", "button_down"}}, up{{"type", "button_up"}};
        const auto gesture = [&](const nlohmann::json& events)
        {
            REQUIRE(SimulateEditorInput(events.dump().c_str()) == 1);
            engine.WaitForNextFrames();
        };

        const auto assertGeometry = [&](const f32 localDelta)
        {
            const auto registry = GetInternalWorld()->GetRegistry();
            const auto& box = registry->Get<BoxCollider>(entity);
            CHECK(box.GetCenter().x == Catch::Approx(center.x + localDelta * 0.5f).margin(0.005f));
            CHECK(box.GetCenter().y == center.y);
            CHECK(box.GetCenter().z == center.z);
            CHECK(box.GetSize().x == Catch::Approx(size.x + localDelta).margin(0.01f));
            CHECK(box.GetSize().y == size.y);
            CHECK(box.GetSize().z == size.z);
            CHECK(registry->Has<editor::SelectedTag>(entity));
            const auto& transform = registry->Get<Transform>(entity);
            CHECK(glm::vec3(transform.GetWorldPosition()) == glm::vec3(origin));
            CHECK(glm::vec3(transform.GetLocalScale()) == glm::vec3(scale));

            const auto fixedHit = GetPhysics().Raycast({fixedFace - right * 2, right}, 8);
            REQUIRE(fixedHit.has_value());
            CHECK(fixedHit->Distance == Catch::Approx(2).margin(0.03f));
            const auto movingHit = GetPhysics().Raycast({desiredFace + right * 2, -right}, 8);
            REQUIRE(movingHit.has_value());
            CHECK(fixedHit->Entity == entity);
            CHECK(movingHit->Entity == entity);
            CHECK(movingHit->Distance == Catch::Approx(3.5f - localDelta * scale.x).margin(0.03f));
        };

        gesture(nlohmann::json::array({move(from), down, move(to),
            {{"type", "key_down"}, {"code", GLFW_KEY_ESCAPE}}, {{"type", "key_up"}, {"code", GLFW_KEY_ESCAPE}}, up}));
        engine.OnEngineThread([&] { assertGeometry(0); CHECK(actions.empty()); });

        gesture(nlohmann::json::array({move(from), down, up}));
        engine.OnEngineThread([&] { assertGeometry(0); CHECK(actions.empty()); });

        gesture(nlohmann::json::array({move(from), down, move(to), up}));
        engine.OnEngineThread([&]
        {
            assertGeometry(0.75f);
            REQUIRE(actions.size() == 1);
            CHECK(GetEngine().GetEditorActions().Undo(actions.front()) == editor::EditorActionReplayResult::Applied);
        });
        engine.WaitForNextFrames();
        engine.OnEngineThread([&]
        {
            assertGeometry(0);
            CHECK(GetEngine().GetEditorActions().Redo(actions.front()) == editor::EditorActionReplayResult::Applied);
        });
        engine.WaitForNextFrames();
        engine.OnEngineThread([&] { assertGeometry(0.75f); CHECK(actions.size() == 1); });
        gesture(nlohmann::json::array({{{"type", "key_down"}, {"code", GLFW_KEY_ESCAPE}}, {{"type", "key_up"}, {"code", GLFW_KEY_ESCAPE}}}));
        engine.OnEngineThread([&]
        {
            const auto world = GetInternalWorld();
            const auto controls = world->GetFiltersRegistry()->Get<editor::TransformationControl>()->First();
            const auto& control = world->GetRegistry()->Get<editor::TransformationControl>(controls);
            CHECK(control.Mode == editor::Movement);
            CHECK(control.UseWorldSpace);
        });
        engine.Stop();
    }, 35000, 1536);
}
