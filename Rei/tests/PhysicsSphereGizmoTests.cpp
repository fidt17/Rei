#include "pch.h"
#include "Modules/Physics/PhysicsService.h"
#include "support/PhysicsGizmoTestSupport.h"
#include "support/PhysicsSceneTestSupport.h"
#include "Engine/Services.h"
#include "Modules/Editor/Actions/EditorActionStore.h"
#include "Modules/Editor/Components/SelectedTag.h"
#include "rei_behaviours/physics/SphereCollider.h"
#include "rei_behaviours/transformation/Transform.h"
#include "Api/EditorApi.h"
#include "Api/ViewportInputApi.h"
#include "Modules/Editor/TransformationControls/TransformationControl.h"
#include <cmath>

using namespace rei;
using namespace rei::physics;
using namespace rei::tests;

TEST_CASE("Sphere collider handle resizes about its center with one undo action", "[native][sphere-edit][physics-gizmos][engine-integration][gl][isolated]")
{
    Isolated([]
    {
        NativeEngineFixture engine(rei::internal::engine::EditorMode, "sphere radius drag", PrepareRenderResources, true);
        engine.WindowSettings = {"Sphere edit", 720, 480, true, false, false};
        engine.Start();

        ecs::Entity entity = ecs::NULL_ENTITY;
        const math::Vector3 origin{0, 0, 5};
        const math::Vector3 scale{1.2f, 2.0f, 0.6f};
        const math::Vector3 center{0.15f, -0.1f, 0.1f};
        const auto rotation = glm::angleAxis(0.32f, glm::vec3(0, 0, 1));
        const auto direction = math::Vector3(1, 0, 0).Rotate(rotation);
        const auto worldCenter = origin + (center * scale).Rotate(rotation);
        constexpr f32 initialRadius = 0.65f;
        constexpr f32 grownRadius = 0.95f;
        math::Vector3 from, to, screenCenter;
        std::vector<u64> actions;
        engine.OnEngineThread([&]
        {
            GetEditorEventsRelay().EditorActionRecordedEvent.append([&](const u64 id) { actions.push_back(id); });
            GetEditorEventsRelay().GridRenderSettingsReceivedEvent(render::GridRenderSettings{false, false, false, 0});
            CreateCamera();
            entity = CreateEntity("sphere for editing");
            ECS_WORLD(GetInternalWorld());
            auto& transform = GET(entity, Transform);
            transform.SetLocalPosition(origin);
            transform.SetLocalScale(scale);
            transform.SetRotation(rotation);
            GetEntityManager().AddBehaviour(entity, SPHERE_COLLIDER_ID, {});
            REQUIRE(GET(entity, SphereCollider).SetBounds(center, initialRadius));
            GET(entity, editor::SelectedTag);
            Refresh();
        });
        engine.WaitForNextFrames();
        const auto selectedFrame = Capture(engine);
        ChangeTransformationMode(editor::EditSphereCollider, false);
        engine.WaitForNextFrames();
        engine.OnEngineThread([&]
        {
            const auto camera = render::Camera::GetMainCamera();
            REQUIRE_FALSE(camera.IsNull());
            screenCenter = camera.Get().WorldToScreenPosition(worldCenter);
            from = camera.Get().WorldToScreenPosition(worldCenter + direction * (initialRadius * 2));
            to = camera.Get().WorldToScreenPosition(worldCenter + direction * (grownRadius * 2));
        });

        const auto editingFrame = Capture(engine);
        const auto handle = Pixel(*editingFrame, static_cast<i32>(std::round(from.x)), static_cast<i32>(std::round(from.y)));
        CHECK(handle[1] > handle[0] + 40);
        CHECK(handle[1] > handle[2] + 40);
        CHECK(Pixel(*editingFrame, static_cast<i32>(std::round(screenCenter.x)), static_cast<i32>(std::round(screenCenter.y))) != handle);
        REQUIRE(editingFrame->Pixels.size() == selectedFrame->Pixels.size());
        CHECK(editingFrame->Pixels != selectedFrame->Pixels);
        SaveCapture("sphere-before.ppm", *selectedFrame);
        SaveCapture("sphere-after.ppm", *editingFrame);

        size_t greenPixels = 0;
        for (size_t i = 0; i < editingFrame->Pixels.size(); i += 4)
        {
            const auto* pixel = editingFrame->Pixels.data() + i;
            if (pixel[1] > pixel[0] + 40 && pixel[1] > pixel[2] + 40) ++greenPixels;
        }
        CHECK(greenPixels > 400);
        CHECK(greenPixels < 2000);


        const auto move = [](const math::Vector3& point) { return nlohmann::json{{"type", "move"}, {"x", point.x}, {"y", point.y}}; };
        const nlohmann::json down{{"type", "button_down"}}, up{{"type", "button_up"}};
        const auto gesture = [&](const nlohmann::json& events)
        {
            REQUIRE(SimulateEditorInput(events.dump().c_str()) == 1);
            engine.WaitForNextFrames();
        };
        const auto assertRadius = [&](const f32 radius)
        {
            ECS_WORLD(GetInternalWorld());
            const auto& sphere = GET(entity, SphereCollider);
            CHECK(sphere.GetRadius() == Catch::Approx(radius).margin(0.01f));
            const auto serialized = GetEntityManager().GetBehaviourRegistry().GetBehaviourData(entity, SPHERE_COLLIDER_ID);
            CHECK(serialized.at("_radius").get<f32>() == Catch::Approx(radius).margin(0.01f));
            CHECK(glm::vec3(sphere.GetCenter()) == glm::vec3(center));
            CHECK(glm::vec3(GET(entity, Transform).GetLocalScale()) == glm::vec3(scale));
            const auto hit = GetPhysics().Raycast({worldCenter + direction * 4, -direction}, 8);
            REQUIRE(hit.has_value());
            CHECK(hit->Entity == entity);
            CHECK(hit->Distance == Catch::Approx(4.0f - radius * 2).margin(0.03f));
        };

        gesture(nlohmann::json::array({move(from), down, move(to),
            {{"type", "key_down"}, {"code", GLFW_KEY_ESCAPE}}, {{"type", "key_up"}, {"code", GLFW_KEY_ESCAPE}}, up}));
        engine.OnEngineThread([&] { assertRadius(initialRadius); CHECK(actions.empty()); });

        gesture(nlohmann::json::array({move(from), down, move(to), up}));
        engine.OnEngineThread([&]
        {
            assertRadius(grownRadius);
            REQUIRE(actions.size() == 1);
            CHECK(GetEngine().GetEditorActions().Undo(actions.front()) == editor::EditorActionReplayResult::Applied);
        });
        engine.WaitForNextFrames();
        engine.OnEngineThread([&]
        {
            assertRadius(initialRadius);
            CHECK(GetEngine().GetEditorActions().Redo(actions.front()) == editor::EditorActionReplayResult::Applied);
        });
        engine.WaitForNextFrames();
        engine.OnEngineThread([&] { assertRadius(grownRadius); CHECK(actions.size() == 1); });
        engine.Stop();
    }, 35000, 1536);
}
