#include "pch.h"
#include "catch_amalgamated.hpp"
#include "Common/Diagnostics/DiagnosticsService.h"
#include "Common/Profiling/ProfileMarkers.h"
#include "Modules/Render/FrameMeshCollector.h"
#include "Modules/Render/Modules/Geometry/GeometryDrawList.h"
#include "Modules/Render/Modules/Lighting/LightingRenderModule.h"
#include "support/NativeRenderPipelineFixture.h"
#include "rei_behaviours/render/SpriteRenderer.h"
#include "rei_behaviours/render/light/AmbientLight.h"
#include "rei_behaviours/render/light/DirectionalLight.h"

using namespace rei;
using namespace rei::tests;

namespace
{
    void SetMainLightBudget(const i32 budget)
    {
        auto settings = GetAssetManager().CreateAsset<render::RendererSettings>();
        settings->SetToneMapping(render::Off);
        settings->SetMaxPointLights(budget);
        GetEngine().SetProjectRendererSettings(settings);
    }

    struct LightingState
    {
        i32 PointCount = -1;
        std::array<f32, REI_MAX_POINT_LIGHTS_COUNT> PointStrengths{};
        std::array<f32, REI_MAX_POINT_LIGHTS_COUNT> PointRanges{};
        std::array<std::array<f32, 3>, REI_MAX_POINT_LIGHTS_COUNT> PointPositions{};
        f32 AmbientStrength = -1;
    };

    LightingState ReadLightingState(NativeEngineFixture& engine)
    {
        LightingState state;
        engine.OnEngineThread([&]
        {
            const auto shader = GetAssetManager().GetById<render::Shader>(REI_SHADER_SIMPLE_LIT_ASSET_ID);
            shader->Use();
            i32 program = 0;
            glGetIntegerv(GL_CURRENT_PROGRAM, &program);
            const auto location = [&](const std::string& name)
            {
                const auto value = shader->GetLocation(name);
                if (value < 0) throw std::runtime_error("Lighting uniform missing: " + name);
                return value;
            };
            glGetUniformiv(program, location("_PointLightsCount"), &state.PointCount);
            glGetUniformfv(program, location("_AmbientLight.Strength"), &state.AmbientStrength);
            for (i32 i = 0; i < REI_MAX_POINT_LIGHTS_COUNT; ++i)
            {
                glGetUniformfv(program, location("_PointLights[" + std::to_string(i) + "].Strength"), &state.PointStrengths[i]);
                glGetUniformfv(program, location("_PointLights[" + std::to_string(i) + "].Range"), &state.PointRanges[i]);
                glGetUniformfv(program, location("_PointLights[" + std::to_string(i) + "].Position"), state.PointPositions[i].data());
            }
            if (glGetError() != GL_NO_ERROR) throw std::runtime_error("Lighting readback encountered GL error");
        });
        return state;
    }

    f32 ExpectedPointBrightness(const i32 count)
    {
        // The center sample is (1/6,1/6,2), lights are (3,0,1), range 10, strength .05.
        // Existing finite-range lighting replaced the old unattenuated expectation.
        constexpr f32 DISTANCE_SQUARED = 326.0f / 36.0f;
        constexpr f32 RANGE = 10;
        constexpr f32 STRENGTH = 0.05f;
        const auto normalizedDistanceSquared = DISTANCE_SQUARED / (RANGE * RANGE);
        const auto envelope = 1.0f - normalizedDistanceSquared * normalizedDistanceSquared;
        const auto attenuation = envelope * envelope / DISTANCE_SQUARED;
        return count * STRENGTH * attenuation * (1.0f + 6.0f / std::sqrt(326.0f));
    }

    void VerifyLightingFrame(NativeEngineFixture& engine, const i32 pointCount, const f32 ambientStrength = 0)
    {
        const auto frame = Capture(engine);
        const auto brightness = ambientStrength + ExpectedPointBrightness(pointCount);
        const auto expected = static_cast<u8>(std::lround(255.0f * (brightness <= 0.0031308f ? 12.92f * brightness : 1.055f * std::pow(brightness, 1.0f / 2.4f) - 0.055f)));
        RequirePixel(Pixel(*frame, frame->Width / 2, frame->Height / 2), {expected, expected, expected, 255}, 2);
        const auto state = ReadLightingState(engine);
        REQUIRE(state.PointCount == pointCount);
        REQUIRE(state.AmbientStrength == ambientStrength);
        for (i32 i = 0; i < REI_MAX_POINT_LIGHTS_COUNT; ++i)
        {
            REQUIRE(state.PointStrengths[i] == (i < pointCount ? 0.05f : 0));
            REQUIRE(state.PointRanges[i] == (i < pointCount ? 10.0f : 0));
            REQUIRE(state.PointPositions[i] == (i < pointCount ? std::array<f32, 3>{3, 0, 1} : std::array<f32, 3>{0, 0, 0}));
        }
        const auto repeated = Capture(engine);
        REQUIRE(repeated->Width == frame->Width);
        REQUIRE(repeated->Height == frame->Height);
        REQUIRE(repeated->Pixels == frame->Pixels);
    }

    ecs::Entity CreateAmbientLight(const f32 strength)
    {
        const auto entity = CreateEntity("pipeline ambient");
        GetEntityManager().AddBehaviour(entity, 7307, nlohmann::json(), false);
        GetInternalWorld()->GetRegistry()->Get<render::AmbientLight>(entity).REI_SET(SerializedField("_strength", strength));
        return entity;
    }
}

TEST_CASE("PIPE01 real engine shaded renderer depth-occludes far mesh", "[native][coverage][coverage-remaining][gl][engine-integration][renderer][isolated]")
{
    Isolated([]
    {
        NativeEngineFixture engine(internal::engine::PlayMode, "renderer", PrepareRenderResources);
        engine.Start();
        engine.OnEngineThread([]
        {
            CreateCamera();
            CreateMesh(1, render::Color(1, 0, 0, 1));
            CreateMesh(2, render::Color(0, 1, 0, 1));
            Refresh();
        });
        const auto frame = Capture(engine);
        RequirePixel(Pixel(*frame, frame->Width / 2, frame->Height / 2), {255, 0, 0, 255});
        engine.Stop();
    }, 30000, 1024);
}

TEST_CASE("PIPE02 real engine MeshRenderer Disable reveals farther mesh", "[native][coverage][coverage-remaining][gl][engine-integration][renderer][isolated]")
{
    Isolated([]
    {
        NativeEngineFixture engine(internal::engine::PlayMode, "renderer", PrepareRenderResources);
        engine.Start();
        ecs::Entity nearEntity = ecs::NULL_ENTITY;
        engine.OnEngineThread([&]
        {
            CreateCamera();
            nearEntity = CreateMesh(1, render::Color(1, 0, 0, 1));
            CreateMesh(2, render::Color(0, 1, 0, 1));
            Refresh();
        });
        auto frame = Capture(engine);
        RequirePixel(Pixel(*frame, frame->Width / 2, frame->Height / 2), {255, 0, 0, 255});
        engine.OnEngineThread([&] { GetInternalWorld()->GetRegistry()->Get<render::MeshRenderer>(nearEntity).Disable(); });
        frame = Capture(engine);
        RequirePixel(Pixel(*frame, frame->Width / 2, frame->Height / 2), {0, 255, 0, 255});
        engine.Stop();
    }, 30000, 1024);
}

TEST_CASE("PIPE03 real engine inactive mesh entity contributes no pixels", "[native][coverage][coverage-remaining][gl][engine-integration][renderer][isolated]")
{
    Isolated([]
    {
        NativeEngineFixture engine(internal::engine::PlayMode, "renderer", PrepareRenderResources);
        engine.Start();
        engine.OnEngineThread([]
        {
            CreateCamera();
            const auto red = CreateMesh(1, render::Color(1, 0, 0, 1));
            GetInternalWorld()->GetRegistry()->Del<ActiveTag>(red);
            Refresh();
        });
        const auto frame = Capture(engine);
        RequirePixel(Pixel(*frame, frame->Width / 2, frame->Height / 2), {0, 0, 0, 255});
        engine.Stop();
    }, 30000, 1024);
}

TEST_CASE("PIPE04 shaded wireframe shaded restores polygon fill and opaque pixel", "[native][coverage][coverage-remaining][gl][engine-integration][renderer][isolated]")
{
    Isolated([]
    {
        NativeEngineFixture engine(internal::engine::PlayMode, "renderer", PrepareRenderResources);
        engine.Start();
        ecs::Entity cameraEntity = ecs::NULL_ENTITY;
        engine.OnEngineThread([&]
        {
            cameraEntity = CreateCamera();
            CreateMesh(1, render::Color(1, 0, 0, 1));
            Refresh();
        });
        auto frame = Capture(engine);
        RequirePixel(Pixel(*frame, frame->Width / 2, frame->Height / 2 - 3), {255, 0, 0, 255});
        engine.OnEngineThread([&] { GetInternalWorld()->GetRegistry()->Get<render::Camera>(cameraEntity).SetRenderMode(WireframeLines); });
        frame = Capture(engine);
        RequirePixel(Pixel(*frame, frame->Width / 2, frame->Height / 2 - 3), {0, 0, 0, 255});
        engine.OnEngineThread([&] { GetInternalWorld()->GetRegistry()->Get<render::Camera>(cameraEntity).SetRenderMode(Shaded); });
        frame = Capture(engine);
        RequirePixel(Pixel(*frame, frame->Width / 2, frame->Height / 2 - 3), {255, 0, 0, 255});
        std::array<i32, 2> polygon{-1, -1};
        std::vector<u32> earlierRenderErrors;
        u32 queryError = GL_NO_ERROR;
        bool hasContext = false;
        engine.OnEngineThread([&]
        {
            hasContext = glfwGetCurrentContext() != nullptr;
            // Drain earlier rendering errors before querying unrelated GL state.
            // Keep them as a separate failing contract, not a glGetIntegerv error.
            for (u32 i = 0; i < 16; ++i)
            {
                const auto error = glGetError();
                if (error == GL_NO_ERROR) break;
                earlierRenderErrors.push_back(error);
            }
            glGetIntegerv(GL_POLYGON_MODE, polygon.data());
            queryError = glGetError();
        });
        CAPTURE(polygon[0], polygon[1], earlierRenderErrors, queryError, hasContext);
        REQUIRE(hasContext);
        CHECK(earlierRenderErrors.empty());
        CHECK(queryError == GL_NO_ERROR);
        // Core profile exposes one polygon mode shared by front/back faces.
        // Keep capacity for compatibility drivers, but do not require a second enum.
        CHECK(polygon[0] == GL_FILL);
        engine.Stop();
    }, 30000, 1024);
}

TEST_CASE("PIPE05 camera depth and normals show geometry and preserve its material", "[native][coverage][coverage-remaining][gl][engine-integration][renderer][characterization][isolated]")
{
    Isolated([]
    {
        NativeEngineFixture engine(internal::engine::PlayMode, "renderer", PrepareRenderResources);
        engine.Start();
        ecs::Entity cameraEntity = ecs::NULL_ENTITY, meshEntity = ecs::NULL_ENTITY;
        std::string materialId;
        engine.OnEngineThread([&]
        {
            cameraEntity = CreateCamera();
            meshEntity = CreateMesh(2, render::Color(1, 0, 0, 1));
            auto& mesh = GetInternalWorld()->GetRegistry()->Get<render::MeshRenderer>(meshEntity);
            auto material = GetAssetManager().CreateAsset<render::Material>(GetAssetManager().GetById<render::Shader>(REI_SHADER_COLOR_OPAQUE_ASSET_ID));
            material->SetColor("_Color", render::Color::Red());
            material->SetDepth(true);
            mesh.SetSharedMaterial(material);
            materialId = material.Id;
            Refresh();
        });
        Capture(engine);
        engine.OnEngineThread([&] { GetInternalWorld()->GetRegistry()->Get<render::Camera>(cameraEntity).SetRenderMode(Depth); });
        auto depth = Capture(engine);
        RequirePixel(Pixel(*depth, depth->Width / 2, depth->Height / 2), {235, 235, 235, 255});
        engine.OnEngineThread([&] { GetInternalWorld()->GetRegistry()->Get<render::Camera>(cameraEntity).SetPerspective(render::Perspective); });
        depth = Capture(engine);
        RequirePixel(Pixel(*depth, depth->Width / 2, depth->Height / 2), {235, 235, 235, 255});
        engine.OnEngineThread([&]
        {
            auto& transform = GetInternalWorld()->GetRegistry()->Get<Transform>(meshEntity);
            auto position = transform.GetLocalPosition();
            position.z = 2;
            transform.SetLocalPosition(position);
        });
        depth = Capture(engine);
        RequirePixel(Pixel(*depth, depth->Width / 2, depth->Height / 2), {220, 220, 220, 255});
        engine.OnEngineThread([&] { GetInternalWorld()->GetRegistry()->Get<render::Camera>(cameraEntity).SetRenderMode(Normals); });
        const auto normals = Capture(engine);
        RequirePixel(Pixel(*normals, normals->Width / 2, normals->Height / 2), {188, 188, 255, 255});
        engine.OnEngineThread([&]
        {
            if (GetInternalWorld()->GetRegistry()->Get<render::MeshRenderer>(meshEntity).GetSharedMaterial().Id != materialId) throw std::runtime_error("Depth pass replaced original mesh material");
            GetInternalWorld()->GetRegistry()->Get<render::Camera>(cameraEntity).SetRenderMode(Shaded);
        });
        const auto frame = Capture(engine);
        RequirePixel(Pixel(*frame, frame->Width / 2, frame->Height / 2), {255, 0, 0, 255});
        engine.Stop();
    }, 30000, 1024);
}

TEST_CASE("SSAO toggle darkens ambient contacts and preserves direct lighting", "[native][gl][engine-integration][renderer][ssao][isolated]")
{
    Isolated([]
    {
        NativeEngineFixture engine(internal::engine::PlayMode, "ambient occlusion lighting", PrepareRenderResources);
        engine.WindowSettings.Width = 128;
        engine.WindowSettings.Height = 96;
        engine.Start();
        assets::AssetRef<render::RendererSettings> profile;
        ecs::Entity ambient = ecs::NULL_ENTITY;
        engine.OnEngineThread([&]
        {
            CreateCamera();
            const auto back = CreateMesh(4, render::Color::White());
            const auto front = CreateMesh(3.7f, render::Color::White());
            ECS_WORLD(GetInternalWorld());
            GET(front, Transform).SetLocalPosition({-2, 0, 0});
            auto material = GetAssetManager().CreateAsset<render::Material>(
                GetAssetManager().GetById<render::Shader>(REI_SHADER_SIMPLE_LIT_OPAQUE_ASSET_ID));
            material->SetColor("_Color", render::Color::White());
            material->SetFloat("_Shininess", 100000);
            material->SetDepth(true);
            GET(back, render::MeshRenderer).SetSharedMaterial(material);
            GET(front, render::MeshRenderer).SetSharedMaterial(material);
            ambient = CreateAmbientLight(0.6f);

            profile = GetAssetManager().CreateAsset<render::RendererSettings>();
            profile->SetToneMapping(render::Off);
            profile->SetFxaaEnabled(false);
            GetEngine().SetProjectRendererSettings(profile);
            Refresh();
        });

        const auto toggle = [&](const bool enabled)
        {
            engine.OnEngineThread([&] { profile->SetAmbientOcclusionEnabled(enabled); });
            return Capture(engine);
        };
        const auto off = toggle(false);
        const auto on = toggle(true);
        const auto mid = off->Width / 2;
        const auto y = off->Height / 2;
        REQUIRE(Pixel(*off, mid, y)[0] > 180);
        i32 darkening = 0;
        for (i32 x = mid - 12; x < mid + 12; ++x)
            darkening = (std::max)(darkening, static_cast<i32>(Pixel(*off, x, y)[0]) - Pixel(*on, x, y)[0]);
        CHECK(darkening > 5);
        CHECK(Pixel(*on, mid - off->Width / 4, y) == Pixel(*off, mid - off->Width / 4, y));
        CHECK(toggle(false)->Pixels == off->Pixels);

        engine.OnEngineThread([&]
        {
            ECS_WORLD(GetInternalWorld());
            GET(ambient, render::AmbientLight).Disable();
            const auto sun = CreateEntity("direct light");
            GetEntityManager().AddBehaviour(sun, 7320, nlohmann::json(), false);
            auto& directional = GET(sun, render::DirectionalLight);
            directional.SetStrength(0.5f);
            directional.SetCastShadows(false);
            Refresh();
        });
        const auto direct = toggle(false);
        REQUIRE(Pixel(*direct, mid, y)[0] > 100);
        CHECK(toggle(true)->Pixels == direct->Pixels);
        engine.Stop();
    }, 30000, 1024);
}

TEST_CASE("GEOMETRY01 renders sprites and draws overlays after post-processing", "[native][gl][engine-integration][renderer][isolated]")
{
    Isolated([]
    {
        NativeEngineFixture engine(internal::engine::PlayMode, "renderer", PrepareRenderResources);
        engine.Start();
        ecs::Entity cameraEntity = ecs::NULL_ENTITY;
        ecs::Entity overlay = ecs::NULL_ENTITY;
        engine.OnEngineThread([&]
        {
            cameraEntity = CreateCamera();
            auto registry = GetInternalWorld()->GetRegistry();
            auto settings = GetAssetManager().CreateAsset<render::RendererSettings>();
            settings->SetToneMapping(render::Off);
            GetEngine().SetProjectRendererSettings(settings);

            const auto spriteEntity = CreateEntity("pipeline sprite");
            registry->Get<Transform>(spriteEntity).SetLocalPosition({0, 0, 1});
            GetEntityManager().AddBehaviour(spriteEntity, 7309, nlohmann::json(), false);
            auto& sprite = registry->Get<render::SpriteRenderer>(spriteEntity);
            sprite.SetSprite(GetAssetManager().GetById<render::Texture>(REI_WHITE_FALLBACK_TEXTURE_ID));
            sprite.SetColor(render::Color::Red());

            overlay = CreateMesh(2, render::Color(0, 1, 0, 1));
            registry->Get<render::MeshRenderer>(overlay).GetSharedMaterial()->SetSortingOrder(SORTING_ORDER_POST_PROCESSING);
            Refresh();
        });

        const auto center = [&]
        {
            const auto frame = Capture(engine);
            return Pixel(*frame, frame->Width / 2, frame->Height / 2);
        };
        const auto spritePixel = center();
        CHECK(spritePixel[0] > 200);
        CHECK(spritePixel[1] == 0);
        CHECK(spritePixel[2] == 0);
        CHECK(spritePixel[3] == 255);

        engine.OnEngineThread([&]
        {
            GetInternalWorld()->GetRegistry()->Get<render::MeshRenderer>(overlay).GetSharedMaterial()->SetSortingOrder(SORTING_ORDER_POST_PROCESSING + 1);
        });
        RequirePixel(center(), {0, 255, 0, 255});

        engine.OnEngineThread([&]
        {
            auto registry = GetInternalWorld()->GetRegistry();
            registry->Get<render::MeshRenderer>(overlay).Disable();
        });
        RequirePixel(center(), spritePixel);
        engine.Stop();
    }, 30000, 1024);
}

TEST_CASE("GEOMETRY02 camera matrices upload once per shader and pass and follow camera motion", "[native][gl][engine-integration][renderer][isolated]")
{
    Isolated([]
    {
        NativeEngineFixture engine(internal::engine::PlayMode, "renderer", PrepareRenderResources);
        engine.Start();
        ecs::Entity camera = ecs::NULL_ENTITY;
        engine.OnEngineThread([&]
        {
            ECS_WORLD(GetInternalWorld());
            camera = CreateCamera();
            CreateMesh(4, render::Color::Red());
            const auto middle = CreateMesh(3, render::Color::Green());
            const auto sharedShader = GetAssetManager().GetById<render::Shader>(REI_SHADER_COLOR_ASSET_ID);
            const auto secondShader = GetAssetManager().CreateAsset<render::Shader>(render::Shader::CreateInstanceFrom(*sharedShader.Get()));
            GET(middle, render::MeshRenderer).GetSharedMaterial()->GetShaderAsset() = secondShader;
            const auto nearMesh = CreateMesh(2, render::Color::Blue());
            GET(nearMesh, Transform).SetLocalPosition({0, 0, 0.5f});

            const auto overlay = CreateMesh(1, render::Color::White());
            GET(overlay, Transform).SetLocalPosition({30, 0, 0});
            GET(overlay, render::MeshRenderer).GetSharedMaterial()->SetSortingOrder(SORTING_ORDER_POST_PROCESSING + 1);
            Refresh();
        });

        const auto before = Capture(engine);
        RequirePixel(Pixel(*before, before->Width / 2, before->Height / 2), {0, 0, 255, 255});

        engine.OnEngineThread([] { REQUIRE(std::string_view(GetProfiler().RequestCapture(1).Status) == "queued"); });
        engine.WaitForNextFrames(3);
        const auto snapshot = GetProfiler().CopySnapshot(profiling::SnapshotView::LastCapture);
        REQUIRE(snapshot.State == profiling::CaptureState::Complete);
        REQUIRE(snapshot.SampleFrames == 1);
        REQUIRE(snapshot.InvalidFrames == 0);
        const auto metricValue = [&](const profiling::Descriptor& marker)
        {
            for (u32 i = 0; i < snapshot.MetricCount; ++i)
                if (snapshot.Metrics[i].Id == marker.Id) return snapshot.Metrics[i].Value;
            throw std::runtime_error("Missing geometry uniform counter");
        };
        CHECK(metricValue(profiling::markers::UNIFORMS_CAMERA) == 6);
        CHECK(metricValue(profiling::markers::UNIFORMS_OBJECT) == 4);

        engine.OnEngineThread([&]
        {
            ECS_WORLD(GetInternalWorld());
            GET(camera, Transform).SetLocalPosition({100, 0, 0});
        });
        const auto after = Capture(engine);
        RequirePixel(Pixel(*after, after->Width / 2, after->Height / 2), {0, 0, 0, 255});
        engine.Stop();
    }, 30000, 1024);
}

TEST_CASE("PIPE06 real engine frame capture exports top-first red and green rows", "[native][coverage][coverage-remaining][gl][engine-integration][renderer][capture][isolated]")
{
    Isolated([]
    {
        NativeEngineFixture engine(internal::engine::PlayMode, "renderer", PrepareRenderResources);
        engine.Start();
        engine.OnEngineThread([]
        {
            CreateCamera();
            const auto canvas = CreateCanvas();
            CreateImage(canvas, render::Color(1, 0, 0, 1), {32, 12}, {0, 6});
            CreateImage(canvas, render::Color(0, 1, 0, 1), {32, 12}, {0, -6});
            Refresh();
        });
        const auto frame = Capture(engine);
        REQUIRE(frame->Width == 32);
        REQUIRE(frame->Height == 24);
        RequirePixel(Pixel(*frame, 16, 3), {255, 0, 0, 255});
        RequirePixel(Pixel(*frame, 16, 20), {0, 255, 0, 255});
        engine.Stop();
    }, 30000, 1024);
}

TEST_CASE("PIPE07 real engine same material color writes reach independent capture pixels", "[native][coverage][coverage-remaining][gl][engine-integration][renderer][isolated]")
{
    Isolated([]
    {
        NativeEngineFixture engine(internal::engine::PlayMode, "renderer", PrepareRenderResources);
        engine.Start();
        ecs::Entity meshEntity = ecs::NULL_ENTITY;
        engine.OnEngineThread([&]
        {
            CreateCamera();
            meshEntity = CreateMesh(1, render::Color(1, 0, 0, 1));
            Refresh();
        });
        auto frame = Capture(engine);
        RequirePixel(Pixel(*frame, frame->Width / 2, frame->Height / 2), {255, 0, 0, 255});
        engine.OnEngineThread([&] { GetInternalWorld()->GetRegistry()->Get<render::MeshRenderer>(meshEntity).GetSharedMaterial()->SetColor("_Color", render::Color(0, 0, 1, 1)); });
        frame = Capture(engine);
        RequirePixel(Pixel(*frame, frame->Width / 2, frame->Height / 2), {0, 0, 255, 255});
        engine.Stop();
    }, 30000, 1024);
}

TEST_CASE("MATERIAL_INSTANCE01 real engine mesh material instance isolates draws and keeps shared assignment", "[native][gl][engine-integration][renderer][isolated]")
{
    Isolated([]
    {
        NativeEngineFixture engine(internal::engine::PlayMode, "renderer", PrepareRenderResources);
        engine.Start();
        ecs::Entity camera = ecs::NULL_ENTITY;
        ecs::Entity front = ecs::NULL_ENTITY;
        ecs::Entity back = ecs::NULL_ENTITY;
        engine.OnEngineThread([&]
        {
            camera = CreateCamera();
            front = CreateMesh(1, render::Color::Red());
            back = CreateMesh(2, render::Color::Green());
            auto registry = GetInternalWorld()->GetRegistry();
            auto& nearMesh = registry->Get<render::MeshRenderer>(front);
            auto& farMesh = registry->Get<render::MeshRenderer>(back);
            const auto shared = nearMesh.GetSharedMaterial();
            farMesh.SetSharedMaterial(shared);
            CHECK(&nearMesh.GetRenderMaterial() == shared.Get());
            auto instance = nearMesh.GetMaterial();
            REQUIRE(instance.IsLoaded());
            CHECK(instance.Id != shared.Id);
            CHECK(nearMesh.GetMaterial().Id == instance.Id);
            CHECK(nearMesh.GetSharedMaterial().Id == shared.Id);
            CHECK(instance->GetShader().GetProgramRevision() == shared->GetShader().GetProgramRevision());
            instance->SetColor("_Color", render::Color::Blue());
            Refresh();
        });

        auto checkCenter = [&](const std::array<u8, 4>& expected)
        {
            const auto frame = Capture(engine);
            RequirePixel(Pixel(*frame, frame->Width / 2, frame->Height / 2), expected);
        };
        checkCenter({0, 0, 255, 255});
        engine.OnEngineThread([&] { GetInternalWorld()->GetRegistry()->Get<render::MeshRenderer>(front).Disable(); });
        checkCenter({255, 0, 0, 255});
        engine.OnEngineThread([&]
        {
            auto registry = GetInternalWorld()->GetRegistry();
            registry->Get<render::MeshRenderer>(front).Enable();
            registry->Get<render::Camera>(camera).SetRenderMode(Depth);
        });
        Capture(engine);
        engine.OnEngineThread([&] { GetInternalWorld()->GetRegistry()->Get<render::Camera>(camera).SetRenderMode(Shaded); });
        checkCenter({0, 0, 255, 255});
        engine.OnEngineThread([&]
        {
            auto& mesh = GetInternalWorld()->GetRegistry()->Get<render::MeshRenderer>(front);
            mesh.ResetMaterialInstance();
            auto shared = mesh.GetSharedMaterial();
            CHECK(&mesh.GetRenderMaterial() == shared.Get());
            shared->SetColor("_Color", render::Color::Green());
        });
        checkCenter({0, 255, 0, 255});
        engine.Stop();
    }, 30000, 1024);
}

TEST_CASE("MESH_ORDER01 sorts opaque commands by nearest depth within ordering boundaries",
    "[native][gl][engine-integration][renderer][mesh-batching][isolated]")
{
    Isolated([]
    {
        NativeEngineFixture engine(internal::engine::PlayMode, "opaque depth sorting", PrepareRenderResources);
        engine.Start();
        engine.OnEngineThread([]
        {
            ECS_WORLD(GetInternalWorld());
            const auto entity = CreateMesh(2, render::Color::Red());
            auto& renderer = GET(entity, render::MeshRenderer);
            const auto& model = *renderer.GetModel().Get();
            auto shared = renderer.GetSharedMaterial();
            shared->GetShaderAsset() = GetAssetManager().GetById<render::Shader>(REI_SHADER_COLOR_OPAQUE_ASSET_ID);
            const auto opaque = render::Material::CreateInstanceFrom(*shared.Get());
            auto alpha = render::Material::CreateInstanceFrom(*shared.Get());
            alpha->GetShaderAsset() = GetAssetManager().GetById<render::Shader>(REI_SHADER_COLOR_ASSET_ID);
            auto later = render::Material::CreateInstanceFrom(*shared.Get());
            later->SetSortingOrder(SORTING_ORDER_DEFAULT + 1);
            const auto make = [&](const render::Material& material, const f32 depth, const ecs::Entity id = ecs::NULL_ENTITY)
            {
                auto matrix = glm::mat4(1);
                matrix[3].z = -depth;
                return render::FrameMesh{id, model, material, matrix};
            };
            const std::array meshes{
                make(*opaque.Get(), 5),
                make(*shared.Get(), 12, entity), make(*shared.Get(), 2, entity), make(*shared.Get(), 9, entity),
                make(*alpha.Get(), 1),
                make(*opaque.Get(), 8), make(*opaque.Get(), 3), make(*opaque.Get(), 3),
                make(*later.Get(), 1)
            };

            const render::GeometrySortingRange range{SORTING_ORDER_DEFAULT, SORTING_ORDER_DEFAULT + 1};
            const render::LightingRenderModule lighting(nullptr);
            render::GeometryMeshBatches batches(lighting);
            batches.Build(meshes, range);
            render::GeometryDrawList draws;
            const auto commands = draws.Build(meshes, range, glm::mat4(1), batches);
            const std::array<size_t, 7> expected{1, 0, 4, 6, 7, 5, 8};
            REQUIRE(commands.size() == expected.size());
            for (size_t index = 0; index < commands.size(); ++index)
                CHECK(commands[index].MeshIndex == expected[index]);
            REQUIRE(commands.front().Batch);
            const std::array<size_t, 3> originalMembers{1, 2, 3};
            CHECK(std::ranges::equal(commands.front().Batch->Members, originalMembers));
        });
        engine.Stop();
    }, 30000, 1024);
}

TEST_CASE("MESH_BATCH03 groups separated opaque meshes without crossing ordered draws", "[native][gl][engine-integration][renderer][mesh-batching][isolated]")
{
    Isolated([]
    {
        NativeEngineFixture engine(internal::engine::PlayMode, "nonadjacent mesh batching", PrepareRenderResources);
        engine.Start();
        ecs::Entity separator = ecs::NULL_ENTITY;
        engine.OnEngineThread([&]
        {
            CreateCamera();
            ECS_WORLD(GetInternalWorld());
            const auto first = CreateMesh(2, render::Color::Red());
            separator = CreateMesh(4, render::Color::Green());
            const auto opaque = GetAssetManager().GetById<render::Shader>(REI_SHADER_COLOR_OPAQUE_ASSET_ID);
            const auto& original = GET(first, render::MeshRenderer);
            original.GetSharedMaterial()->GetShaderAsset() = opaque;
            GET(separator, render::MeshRenderer).GetSharedMaterial()->GetShaderAsset() = opaque;
            for (const f32 offset : {-1.0f, 1.0f})
            {
                const auto entity = CreateMesh(2, render::Color::Red());
                auto& instance = GET(entity, render::MeshRenderer);
                instance.SetModel(GET(first, render::MeshRenderer).GetModel());
                instance.SetSharedMaterial(GET(first, render::MeshRenderer).GetSharedMaterial());
                GET(entity, Transform).SetLocalPosition({offset, 0, 0});
            }
            Refresh();
        });

        const auto checkDraws = [&](const u64 draws, const u64 instanced)
        {
            engine.OnEngineThread([] { REQUIRE(std::string_view(GetProfiler().RequestCapture(1).Status) == "queued"); });
            engine.WaitForNextFrames(3);
            const auto snapshot = GetProfiler().CopySnapshot(profiling::SnapshotView::LastCapture);
            REQUIRE(snapshot.State == profiling::CaptureState::Complete);
            const auto value = [&](const u64 id)
            {
                for (u32 index = 0; index < snapshot.MetricCount; ++index)
                    if (snapshot.Metrics[index].Id == id) return snapshot.Metrics[index].Value;
                throw std::runtime_error("Missing mesh batching counter");
            };
            CHECK(value(profiling::markers::GEOMETRY_MESH_DRAWS.Id) == draws);
            CHECK(value(profiling::markers::GEOMETRY_INSTANCED_DRAWS.Id) == instanced);
        };
        checkDraws(2, 1);
        engine.OnEngineThread([&]
        {
            ECS_WORLD(GetInternalWorld());
            GET(separator, render::MeshRenderer).GetSharedMaterial()->SetSortingOrder(SORTING_ORDER_DEFAULT + 1);
        });
        checkDraws(4, 0);
        engine.OnEngineThread([&]
        {
            ECS_WORLD(GetInternalWorld());
            auto material = GET(separator, render::MeshRenderer).GetSharedMaterial();
            material->SetSortingOrder(SORTING_ORDER_DEFAULT);
            material->GetShaderAsset() = GetAssetManager().GetById<render::Shader>(REI_SHADER_COLOR_ASSET_ID);
        });
        checkDraws(4, 0);
        engine.Stop();
    }, 30000, 1024);
}

TEST_CASE("MESH_BATCH01 mesh batching requires three compatible objects and preserves rendered pixels", "[native][gl][engine-integration][renderer][mesh-batching][isolated]")
{
    Isolated([]
    {
        NativeEngineFixture engine(internal::engine::PlayMode, "mesh instances", PrepareRenderResources);
        engine.Start();
        ecs::Entity left = ecs::NULL_ENTITY;
        ecs::Entity right = ecs::NULL_ENTITY;
        ecs::Entity center = ecs::NULL_ENTITY;
        engine.OnEngineThread([&]
        {
            CreateCamera();
            left = CreateMesh(2, render::Color::Red());
            right = CreateMesh(2, render::Color::Red());
            ECS_WORLD(GetInternalWorld());
            GET(left, Transform).SetLocalPosition({-1.7f, 0, 0});
            GET(right, Transform).SetLocalPosition({1.7f, 0, 0});
            GET(left, Transform).SetLocalScale({0.5f, 0.5f, 1});
            GET(right, Transform).SetLocalScale({0.5f, 0.5f, 1});
            GET(left, render::MeshRenderer).GetSharedMaterial()->GetShaderAsset() =
                GetAssetManager().GetById<render::Shader>(REI_SHADER_COLOR_OPAQUE_ASSET_ID);
            GET(right, render::MeshRenderer).SetModel(GET(left, render::MeshRenderer).GetModel());
            GET(right, render::MeshRenderer).SetSharedMaterial(GET(left, render::MeshRenderer).GetSharedMaterial());
            Refresh();
        });
        const auto checkCounts = [&](const u64 instances, const u64 draws)
        {
            engine.OnEngineThread([] { REQUIRE(std::string_view(GetProfiler().RequestCapture(1).Status) == "queued"); });
            engine.WaitForNextFrames(3);
            const auto snapshot = GetProfiler().CopySnapshot(profiling::SnapshotView::LastCapture);
            REQUIRE(snapshot.State == profiling::CaptureState::Complete);
            const auto value = [&](const u64 id)
            {
                for (u32 index = 0; index < snapshot.MetricCount; ++index)
                    if (snapshot.Metrics[index].Id == id) return snapshot.Metrics[index].Value;
                throw std::runtime_error("Missing mesh batching counter");
            };
            CHECK(value(profiling::markers::FRAME_MESH_COLLECTED.Id) == instances);
            CHECK(value(profiling::markers::GEOMETRY_MESH_INSTANCES.Id) == instances);
            CHECK(value(profiling::markers::GEOMETRY_MESH_DRAWS.Id) == draws);
        };
        checkCounts(2, 2);
        engine.OnEngineThread([&]
        {
            ECS_WORLD(GetInternalWorld());
            center = CreateMesh(2, render::Color::Red());
            GET(center, Transform).SetLocalScale({0.25f, 0.5f, 1});
            GET(center, render::MeshRenderer).SetModel(GET(left, render::MeshRenderer).GetModel());
            GET(center, render::MeshRenderer).SetSharedMaterial(GET(left, render::MeshRenderer).GetSharedMaterial());
            Refresh();
        });
        checkCounts(3, 1);
        const auto batched = Capture(engine);
        const auto hasRed = [&](const i32 xStart, const i32 xEnd)
        {
            for (i32 x = xStart; x < xEnd; ++x)
                if (Pixel(*batched, x, batched->Height / 2)[0] == 255) return true;
            return false;
        };
        CHECK(hasRed(0, batched->Width / 3));
        CHECK(Pixel(*batched, batched->Width / 2, batched->Height / 2)[0] == 255);
        CHECK(hasRed(batched->Width * 2 / 3, batched->Width));

        engine.OnEngineThread([&]
        {
            ECS_WORLD(GetInternalWorld());
            REQUIRE(GET(right, render::MeshRenderer).GetMaterial().IsLoaded());
        });
        checkCounts(3, 3);
        CHECK(Capture(engine)->Pixels == batched->Pixels);

        engine.OnEngineThread([&]
        {
            ECS_WORLD(GetInternalWorld());
            GET(right, render::MeshRenderer).ResetMaterialInstance();
            GET(left, render::MeshRenderer).GetSharedMaterial()->SetColor("_Color", {1, 0, 0, 0.5f});
        });
        checkCounts(3, 1);
        CHECK(Capture(engine)->Pixels == batched->Pixels);

        engine.OnEngineThread([&]
        {
            ECS_WORLD(GetInternalWorld());
            auto material = GET(left, render::MeshRenderer).GetSharedMaterial();
            material->GetShaderAsset() = GetAssetManager().GetById<render::Shader>(REI_SHADER_COLOR_ASSET_ID);
            material->SetColor("_Color", render::Color::Red());
        });
        checkCounts(3, 3);
        CHECK(Capture(engine)->Pixels == batched->Pixels);

        engine.OnEngineThread([&]
        {
            ECS_WORLD(GetInternalWorld());
            GET(left, render::MeshRenderer).GetSharedMaterial()->SetColor("_Color", {1, 0, 0, 0.5f});
        });
        checkCounts(3, 3);
        CHECK(Capture(engine)->Pixels != batched->Pixels);
        engine.OnEngineThread([&]
        {
            ECS_WORLD(GetInternalWorld());
            GET(right, render::MeshRenderer).Disable();
            GET(center, render::MeshRenderer).Disable();
        });
        checkCounts(1, 1);

        ecs::Entity light = ecs::NULL_ENTITY;
        engine.OnEngineThread([&]
        {
            ECS_WORLD(GetInternalWorld());
            auto material = GetAssetManager().CreateAsset<render::Material>(
                GetAssetManager().GetById<render::Shader>(REI_SHADER_SIMPLE_LIT_OPAQUE_ASSET_ID));
            material->SetColor("_Color", render::Color::White());
            GET(left, render::MeshRenderer).SetSharedMaterial(material);
            GET(right, render::MeshRenderer).SetSharedMaterial(material);
            GET(center, render::MeshRenderer).SetSharedMaterial(material);
            GET(right, render::MeshRenderer).Enable();
            GET(center, render::MeshRenderer).Enable();
            light = CreatePointLight();
            GET(light, Transform).SetLocalPosition({-1.7f, 0, 1.8f});
            GET(light, render::PointLight).SetRange(0.5f);
            CreateAmbientLight(0.2f);
            Refresh();
        });
        checkCounts(3, 3);
        engine.OnEngineThread([&]
        {
            ECS_WORLD(GetInternalWorld());
            GET(light, Transform).SetLocalPosition({100, 0, 0});
        });
        checkCounts(3, 1);
        engine.Stop();
    }, 30000, 1024);
}

TEST_CASE("PIPE08 real engine destroying active camera clears frame to no-camera black", "[native][coverage][coverage-remaining][gl][engine-integration][renderer][isolated]")
{
    Isolated([]
    {
        NativeEngineFixture engine(internal::engine::PlayMode, "renderer", PrepareRenderResources);
        engine.Start();
        ecs::Entity cameraEntity = ecs::NULL_ENTITY;
        engine.OnEngineThread([&]
        {
            cameraEntity = CreateCamera();
            CreateMesh(1, render::Color(1, 0, 0, 1));
            Refresh();
        });
        Capture(engine);
        engine.OnEngineThread([&] { GetEntityManager().Destroy(cameraEntity); Refresh(); });
        const auto frame = Capture(engine);
        RequirePixel(Pixel(*frame, frame->Width / 2, frame->Height / 2), {0, 0, 0, 255});
        engine.Stop();
    }, 30000, 1024);
}

TEST_CASE("PIPE09 real engine lit shader with zero lights renders black", "[native][coverage][coverage-remaining][gl][engine-integration][renderer][lighting][isolated]")
{
    Isolated([]
    {
        NativeEngineFixture engine(internal::engine::PlayMode, "renderer", PrepareRenderResources);
        engine.Start();
        engine.OnEngineThread([] { CreateLitMeshWithLights(0); Refresh(); });
        const auto frame = Capture(engine);
        RequirePixel(Pixel(*frame, frame->Width / 2, frame->Height / 2), {0, 0, 0, 255});
        engine.Stop();
    }, 30000, 1024);
}

TEST_CASE("PIPE10 real engine four point lights produce independently computed diffuse and specular pixel", "[native][coverage][coverage-remaining][gl][engine-integration][renderer][lighting][isolated]")
{
    Isolated([]
    {
        NativeEngineFixture engine(internal::engine::PlayMode, "renderer", PrepareRenderResources);
        engine.Start();
        engine.OnEngineThread([] { CreateLitMeshWithLights(4); Refresh(); });
        const auto frame = Capture(engine);
        // Orthographic center pixel: world x/y = +/-1/6; light at (3,0,1), mesh z=2.
        // Four strengths .05; shininess 0 makes specular 1. Diffuse = 6/sqrt(326).
        const auto brightness = ExpectedPointBrightness(4);
        const auto expected = static_cast<u8>(std::lround(255.0f * (1.055f * std::pow(brightness, 1.0f / 2.4f) - 0.055f)));
        RequirePixel(Pixel(*frame, frame->Width / 2, frame->Height / 2), {expected, expected, expected, 255}, 2);
        engine.Stop();
    }, 30000, 1024);
}

TEST_CASE("PIPE11 real engine ninth point light stays outside eight-slot shader cap", "[native][coverage][coverage-remaining][gl][engine-integration][renderer][lighting][isolated]")
{
    Isolated([]
    {
        NativeEngineFixture engine(internal::engine::PlayMode, "renderer", PrepareRenderResources);
        engine.Start();
        engine.OnEngineThread([] { CreateLitMeshWithLights(9); Refresh(); SetMainLightBudget(8); });
        const auto frame = Capture(engine);
        const auto brightness = ExpectedPointBrightness(8);
        const auto expected = static_cast<u8>(std::lround(255.0f * (1.055f * std::pow(brightness, 1.0f / 2.4f) - 0.055f)));
        RequirePixel(Pixel(*frame, frame->Width / 2, frame->Height / 2), {expected, expected, expected, 255}, 2);
        engine.Stop();
    }, 30000, 1024);
}

TEST_CASE("PIPE15 real engine point light lifecycle agrees with shader uniforms and pixels", "[native][gl][engine-integration][renderer][lighting][isolated]")
{
    Isolated([]
    {
        NativeEngineFixture engine(internal::engine::PlayMode, "lighting-point", PrepareRenderResources);
        engine.Start();
        engine.OnEngineThread([] { CreateLitMeshWithLights(0); Refresh(); SetMainLightBudget(8); });
        VerifyLightingFrame(engine, 0);
        std::vector<ecs::Entity> lights(9, ecs::NULL_ENTITY);
        for (i32 i = 0; i < 9; ++i)
        {
            engine.OnEngineThread([&] { lights[i] = CreatePointLight(); });
            VerifyLightingFrame(engine, std::min(i + 1, 8));
        }
        engine.OnEngineThread([&] { GetEntityManager().DeleteBehaviour(lights[8], 7306); });
        VerifyLightingFrame(engine, 8);
        engine.OnEngineThread([&] { GetInternalWorld()->GetRegistry()->Get<render::PointLight>(lights[0]).Disable(); });
        VerifyLightingFrame(engine, 7);
        engine.OnEngineThread([&] { GetInternalWorld()->GetRegistry()->Get<render::PointLight>(lights[0]).Enable(); });
        VerifyLightingFrame(engine, 8);
        engine.OnEngineThread([&] { GetInternalWorld()->GetRegistry()->Del<ActiveTag>(lights[0]); });
        VerifyLightingFrame(engine, 7);
        engine.OnEngineThread([&] { GetInternalWorld()->GetRegistry()->Get<ActiveTag>(lights[0]); });
        VerifyLightingFrame(engine, 8);
        engine.OnEngineThread([&]
        {
            for (i32 i = 0; i < 7; ++i) GetEntityManager().Destroy(lights[i]);
        });
        VerifyLightingFrame(engine, 1);
        engine.OnEngineThread([&] { GetEntityManager().Destroy(lights[7]); });
        VerifyLightingFrame(engine, 0);
        engine.Stop();
    }, 30000, 1024);
}

TEST_CASE("PIPE16 real engine ambient lifecycle agrees with shader uniforms and pixels", "[native][gl][engine-integration][renderer][lighting][isolated]")
{
    Isolated([]
    {
        NativeEngineFixture engine(internal::engine::PlayMode, "lighting-ambient", PrepareRenderResources);
        engine.Start();
        ecs::Entity first = ecs::NULL_ENTITY, second = ecs::NULL_ENTITY;
        engine.OnEngineThread([&]
        {
            CreateLitMeshWithLights(0);
            first = CreateAmbientLight(0.25f);
            second = CreateAmbientLight(0.1f);
        });
        VerifyLightingFrame(engine, 0, 0.25f);
        engine.OnEngineThread([&] { GetInternalWorld()->GetRegistry()->Get<render::AmbientLight>(first).Disable(); });
        VerifyLightingFrame(engine, 0, 0.1f);
        engine.OnEngineThread([&] { GetInternalWorld()->GetRegistry()->Del<ActiveTag>(second); });
        VerifyLightingFrame(engine, 0);
        engine.OnEngineThread([&] { GetInternalWorld()->GetRegistry()->Get<render::AmbientLight>(first).Enable(); });
        VerifyLightingFrame(engine, 0, 0.25f);
        engine.OnEngineThread([&] { GetEntityManager().DeleteBehaviour(first, 7307); });
        VerifyLightingFrame(engine, 0);
        engine.OnEngineThread([&] { GetInternalWorld()->GetRegistry()->Get<ActiveTag>(second); });
        VerifyLightingFrame(engine, 0, 0.1f);
        engine.OnEngineThread([&] { GetEntityManager().Destroy(second); });
        VerifyLightingFrame(engine, 0);
        engine.Stop();
    }, 30000, 1024);
}

TEST_CASE("sRGB real engine presents authoring gray through scene and postprocessing once", "[native][gl][engine-integration][renderer][srgb][isolated]")
{
    Isolated([]
    {
        NativeEngineFixture engine(internal::engine::PlayMode, "renderer", PrepareRenderResources);
        engine.Start();
        engine.OnEngineThread([]
        {
            CreateCamera();
            CreateMesh(1, render::Color(128.0f / 255.0f, 128.0f / 255.0f, 128.0f / 255.0f, 1));
            Refresh();
            CHECK(glIsEnabled(GL_FRAMEBUFFER_SRGB) == GL_TRUE);
        });
        const auto frame = Capture(engine);
        RequirePixel(Pixel(*frame, frame->Width / 2, frame->Height / 2), {128, 128, 128, 255});
        engine.Stop();
    }, 30000, 1024);
}

TEST_CASE("Debug overlay preserves framebuffer sRGB in visible and hidden frames", "[native][gl][engine-integration][renderer][srgb][isolated]")
{
    Isolated([]
    {
        NativeEngineFixture engine(internal::engine::PlayMode, "debug overlay", PrepareRenderResources);
        engine.WindowSettings.Width = 640;
        engine.WindowSettings.Height = 400;
        engine.Start();
        engine.OnEngineThread([]
        {
            CreateCamera();
            CreateMesh(1, render::Color::White());
            Refresh();
        });

        const auto capture = [&](const bool showOverlay, const bool framebufferSrgb)
        {
            engine.OnEngineThread([&]
            {
                if (GetDiagnostics().IsDebugOverlayEnabled() != showOverlay) GetDiagnostics().ToggleDebugOverlay();
                if (framebufferSrgb) glEnable(GL_FRAMEBUFFER_SRGB);
                else glDisable(GL_FRAMEBUFFER_SRGB);
            });
            const auto frame = Capture(engine);
            engine.OnEngineThread([&] { CHECK((glIsEnabled(GL_FRAMEBUFFER_SRGB) == GL_TRUE) == framebufferSrgb); });
            return frame;
        };

        for (const bool framebufferSrgb : {false, true})
        {
            const auto hidden = capture(false, framebufferSrgb);
            const auto visible = capture(true, framebufferSrgb);
            CHECK(visible->Pixels != hidden->Pixels);
            CHECK(capture(false, framebufferSrgb)->Pixels == hidden->Pixels);
        }
        engine.Stop();
    }, 30000, 1024);
}

TEST_CASE("PIPE_CULL01 real renderer chooses fifth nearby light and responds to object motion", "[native][gl][engine-integration][renderer][lighting][lighting-culling][isolated]")
{
    Isolated([]
    {
        NativeEngineFixture engine(internal::engine::PlayMode, "renderer", PrepareRenderResources);
        engine.Start();
        ecs::Entity meshEntity = ecs::NULL_ENTITY;
        ecs::Entity nearby = ecs::NULL_ENTITY;
        engine.OnEngineThread([&]
        {
            CreateCamera();
            meshEntity = CreateMesh(2, render::Color::White());
            auto material = GetAssetManager().CreateAsset<render::Material>(GetAssetManager().GetById<render::Shader>(REI_SHADER_SIMPLE_LIT_ASSET_ID));
            material->SetColor("_Color", render::Color::White());
            material->SetFloat("_Shininess", 0);
            GetInternalWorld()->GetRegistry()->Get<render::MeshRenderer>(meshEntity).SetSharedMaterial(material);
            for (i32 i = 0; i < 4; ++i)
            {
                const auto distant = CreatePointLight();
                GetInternalWorld()->GetRegistry()->Get<Transform>(distant).SetLocalPosition({100 + static_cast<f32>(i), 0, 1});
            }
            nearby = CreatePointLight();
            Refresh();
        });
        VerifyLightingFrame(engine, 1);
        engine.OnEngineThread([&]
        {
            // Move geometry away while keeping origin nearby: only complete model bounds can reject.
            GetInternalWorld()->GetRegistry()->Get<Transform>(meshEntity).SetLocalScale({0.01f, 0.01f, 1});
            GetInternalWorld()->GetRegistry()->Get<Transform>(meshEntity).SetLocalPosition({-30, 0, 0});
        });
        Capture(engine);
        const auto empty = ReadLightingState(engine);
        REQUIRE(empty.PointCount == 0);
        for (const auto strength : empty.PointStrengths) REQUIRE(strength == 0);
        engine.OnEngineThread([&]
        {
            GetInternalWorld()->GetRegistry()->Get<Transform>(meshEntity).SetLocalScale({1, 1, 1});
            GetInternalWorld()->GetRegistry()->Get<Transform>(meshEntity).SetLocalPosition({0, 0, 0});
        });
        VerifyLightingFrame(engine, 1);
        engine.OnEngineThread([&]
        {
            GetInternalWorld()->GetRegistry()->Get<Transform>(nearby).SetLocalPosition({-100, 0, 1});
        });
        VerifyLightingFrame(engine, 0);
        engine.Stop();
    }, 30000, 1024);
}

namespace
{
    void VerifyProjectRenderingSettings(const internal::engine::EngineMode mode, const bool isEditor)
    {
    NativeEngineFixture engine(mode, "renderer", PrepareRenderResources, isEditor);
    engine.Start();
    engine.OnEngineThread([] { GetEditorEventsRelay().GridRenderSettingsReceivedEvent(render::GridRenderSettings{false, false, false, 0}); });
    assets::AssetRef<render::RendererSettings> settings;
    engine.OnEngineThread([&]
    {
        CreateLitMeshWithLights(9);
        Refresh();
        settings = GetAssetManager().CreateAsset<render::RendererSettings>();
        settings->SetToneMapping(render::Off);
        GetEngine().SetProjectRendererSettings(settings);
        CreateAmbientLight(0.1f);
        Refresh();
    });
    VerifyLightingFrame(engine, 4, 0.1f);
    for (const i32 limit : {4, 0, 8, 2})
    {
        engine.OnEngineThread([&] { settings->SetMaxPointLights(limit); });
        VerifyLightingFrame(engine, limit, 0.1f);
    }
    engine.OnEngineThread([&]
    {
        auto replacement = GetAssetManager().CreateAsset<render::RendererSettings>();
        replacement->SetToneMapping(render::Off);
        replacement->SetMaxPointLights(6);
        GetEngine().SetProjectRendererSettings(replacement);
    });
    VerifyLightingFrame(engine, 6, 0.1f);
    engine.OnEngineThread([&] { GetEngine().SetProjectRendererSettings({}); });
    VerifyLightingFrame(engine, 4, 0.1f);
    // Project settings also control the final pass in both modes.
    engine.OnEngineThread([&] { settings->SetMaxPointLights(0); settings->SetExposure(1); GetEngine().SetProjectRendererSettings(settings); });
    auto frame = Capture(engine);
    RequirePixel(Pixel(*frame, frame->Width / 2, frame->Height / 2), {124, 124, 124, 255}, 2);
    engine.OnEngineThread([&] { settings->SetToneMapping(render::Reinhard); });
    frame = Capture(engine);
    RequirePixel(Pixel(*frame, frame->Width / 2, frame->Height / 2), {113, 113, 113, 255}, 2);
    engine.Stop();
    }
}

TEST_CASE("PIPE_BUDGET01 real renderer applies live and replaced project budgets to uniforms and pixels", "[native][gl][engine-integration][renderer][lighting][isolated]")
{
    Isolated([] { VerifyProjectRenderingSettings(internal::engine::PlayMode, false); }, 30000, 1024);
}

TEST_CASE("PIPE_EDITOR_PROFILE01 editor follows project lighting exposure and tone mapping", "[native][gl][engine-integration][renderer][lighting][hdr][isolated]")
{
    Isolated([] { VerifyProjectRenderingSettings(internal::engine::EditorMode, true); }, 30000, 1024);
}

TEST_CASE("PIPE_LIGHT_HELPERS01 point sources do not draw marker cubes in editor mode", "[native][gl][engine-integration][renderer][lighting][isolated]")
{
    Isolated([]
    {
        NativeEngineFixture engine(internal::engine::EditorMode, "renderer", PrepareRenderResources, true);
        engine.Start();
        engine.OnEngineThread([]
        {
            GetEditorEventsRelay().GridRenderSettingsReceivedEvent(render::GridRenderSettings{false, false, false, 0});
            CreateCamera();
            const auto light = CreatePointLight();
            GetInternalWorld()->GetRegistry()->Get<Transform>(light).SetLocalPosition({0, 0, 2});
            GetInternalWorld()->GetRegistry()->Get<render::PointLight>(light).SetStrength(1);
            Refresh();
        });
        const auto frame = Capture(engine);
        RequirePixel(Pixel(*frame, frame->Width / 2, frame->Height / 2), {0, 0, 0, 255});
        engine.Stop();
    }, 30000, 1024);
}
