#include "pch.h"
#include "Modules/Physics/PhysicsService.h"
#include "support/PhysicsGizmoTestSupport.h"
#include "support/PhysicsSceneTestSupport.h"
#include "Common/Profiling/ProfileMarkers.h"
#include "Engine/Services.h"
#include "Modules/Editor/Components/SelectedTag.h"
#include "Modules/Render/Mesh/VertexObjects/CubeVertexObject.h"
#include "rei_behaviours/physics/BoxCollider.h"
#include "rei_behaviours/transformation/Transform.h"
#include "Api/EditorApi.h"
#include "Api/ViewportInputApi.h"
#include "Modules/Editor/Actions/EditorActionStore.h"
#include "Modules/Editor/TransformationControls/TransformationControl.h"

using namespace rei;
using namespace rei::physics;
using namespace rei::tests;

TEST_CASE("Selected BoxCollider draws a green frame in the editor viewport", "[native][physics-gizmos][box-collider][engine-integration][gl][isolated]")
{
    Isolated([]
    {
        NativeEngineFixture engine(rei::internal::engine::EditorMode, "box collider frame", PrepareRenderResources, true);
        engine.WindowSettings = {"BoxCollider preview", 720, 480, true, false, false};
        engine.Start();

        ecs::Entity box = ecs::NULL_ENTITY;
        engine.OnEngineThread([&]
        {
            GetEditorEventsRelay().GridRenderSettingsReceivedEvent(render::GridRenderSettings{false, false, false, 0});
            const auto registry = GetInternalWorld()->GetRegistry();
            const auto camera = CreateCamera();
            registry->Get<render::Camera>(camera).REI_SET(SerializedField("_backgroundColor",
                {{"r", {{"Value", 0.10f}}}, {"g", {{"Value", 0.12f}}}, {"b", {{"Value", 0.16f}}}, {"a", {{"Value", 1.0f}}}}));

            box = CreateEntity("collider preview");
            auto& transform = registry->Get<Transform>(box);
            transform.SetLocalPosition({0, 0, 5});
            transform.SetLocalScale({1.15f, 0.8f, 1.0f});
            transform.SetRotation(math::Vector3(18, 32, -12));

            auto& renderer = GetEntityManager().AddBehaviour<render::MeshRenderer>(box);
            auto model = GetAssetManager().CreateAsset<render::Model>("preview cube",
                render::CubeVertexObject({}, {1.95f, 1.65f, 1.8f}).GenerateMesh());
            auto material = GetAssetManager().CreateAsset<render::Material>(GetAssetManager().GetById<render::Shader>(REI_SHADER_COLOR_ASSET_ID));
            material->SetColor("_Color", render::Color(0.37f, 0.43f, 0.53f));
            material->SetDepth(true);
            renderer.SetModel(model);
            renderer.SetSharedMaterial(material);
            registry->Get<editor::SelectedTag>(box);
            Refresh();
        });

        const auto before = Capture(engine);
        engine.OnEngineThread([&]
        {
            GetEntityManager().AddBehaviour(box, BOX_COLLIDER_ID, SerializedField("_size", VectorFields(2.2f, 1.8f, 2.0f)));
            Refresh();
        });
        const auto selected = Capture(engine);
        engine.OnEngineThread([]
        {
            REQUIRE(std::string_view(GetProfiler().RequestCapture(3).Status) == "queued");
        });
        engine.WaitForNextFrames(5);
        const auto profile = GetProfiler().CopySnapshot(profiling::SnapshotView::LastCapture);
        REQUIRE(profile.FrameCount == 3);
        REQUIRE(profile.InvalidFrames == 0);
        const auto metrics = std::span(profile.Metrics).first(profile.MetricCount);
        const auto callbacks = std::ranges::find(metrics, profiling::markers::GIZMO_SELECTION_CALLBACK.Id, &profiling::Metric::Id);
        REQUIRE(callbacks != metrics.end());
        CHECK(callbacks->Calls == 3);
        engine.OnEngineThread([&]
        {
            GetEntityManager().GetBehaviourRegistry().SetBehaviourData(box, BOX_COLLIDER_ID,
                SerializedField("_center", VectorFields(1.2f, 0, 0)));
            Refresh();
        });
        const auto offset = Capture(engine);
        engine.OnEngineThread([&]
        {
            GetInternalWorld()->GetRegistry()->Del<editor::SelectedTag>(box);
            Refresh();
        });
        const auto deselected = Capture(engine);
        REQUIRE(selected->Width == before->Width);
        REQUIRE(selected->Height == before->Height);

        const auto greenPixels = [](const CapturedFrame& frame)
        {
            size_t count = 0;
            size_t sumX = 0;
            for (size_t i = 0; i < frame.Pixels.size(); i += 4)
            {
                const auto* rgba = frame.Pixels.data() + i;
                if (rgba[1] <= rgba[0] + 24 || rgba[1] <= rgba[2] + 24) continue;
                ++count;
                sumX += i / 4 % frame.Width;
            }
            return std::pair(count, sumX);
        };
        const auto [selectedCount, selectedSumX] = greenPixels(*selected);
        const auto [offsetCount, offsetSumX] = greenPixels(*offset);
        REQUIRE(selectedCount > greenPixels(*before).first + 100);
        REQUIRE(offsetCount > 100);
        CHECK(offsetSumX / offsetCount > selectedSumX / selectedCount + 30);
        CHECK(greenPixels(*deselected).first == 0);

        SaveCapture("box-before.ppm", *selected);
        SaveCapture("box-after.ppm", *offset);
        engine.Stop();
    }, 35000, 1536);
}
