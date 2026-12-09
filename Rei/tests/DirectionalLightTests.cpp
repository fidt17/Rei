#include "pch.h"
#include "catch_amalgamated.hpp"
#include "Common/Math/ClipVolume.h"
#include "Common/Profiling/ProfileMarkers.h"
#include "glm/gtc/matrix_transform.hpp"
#include "support/NativeRenderPipelineFixture.h"
#include "Modules/Render/Modules/Lighting/LightGizmoGeometry.h"
#include "Modules/Render/Modules/Lighting/Shadows/Maps/DirectionalShadowCascades.h"
#include "rei_behaviours/render/light/DirectionalLight.h"

using namespace rei;
using namespace rei::tests;

TEST_CASE("Directional gizmo draws parallel rays in the light's world direction", "[native][light-gizmos][directional-light]")
{
    const glm::vec3 position(2, 4, -3);
    const auto rotation = glm::angleAxis(glm::radians(65.0f), glm::vec3(0, 1, 0));
    const auto forward = rotation * glm::vec3(0, 0, 1);
    const auto shape = render::light_gizmo_geometry::Directional(position, rotation);
    REQUIRE_FALSE(shape.Outer.empty());
    for (const auto& vertex : shape.Outer)
        CHECK(glm::dot(vertex - position, forward) == Catch::Approx(0.0f).margin(0.00001f));
    REQUIRE(shape.Inner.size() == 50);
    for (size_t ray = 0; ray < shape.Inner.size(); ray += 10)
    {
        const auto start = shape.Inner[ray];
        const auto tip = shape.Inner[ray + 1];
        CHECK(glm::distance(tip - start, forward * 1.7f) < 0.00001f);
        for (size_t fin = ray + 2; fin < ray + 10; fin += 2)
        {
            CHECK(glm::distance(shape.Inner[fin], tip) < 0.00001f);
            CHECK(glm::dot(shape.Inner[fin + 1] - tip, forward) < 0);
        }
    }
}

TEST_CASE("Directional shadow clip volume retains boxes touching orthographic planes", "[native][directional-light]")
{
    const auto projection = glm::ortho(-4.0f, 4.0f, -4.0f, 4.0f, 1.0f, 10.0f);
    math::Bounds box;
    box.Include({-0.5f, -0.5f, -0.5f});
    box.Include({0.5f, 0.5f, 0.5f});
    const auto intersects = [&](const glm::vec3& position, const math::ClipNearPlane nearPlane = math::ClipNearPlane::Test)
    {
        return math::IntersectsClipVolume(box, projection * glm::translate(glm::mat4(1), position), nearPlane);
    };

    CHECK(intersects({4.5f, 0, -3}));
    CHECK(intersects({0, -4.25f, -3}));
    CHECK(intersects({0, 0, -10.5f}));
    CHECK(intersects({0, 0, -0.5f}));
    CHECK_FALSE(intersects({4.6f, 0, -3}));
    CHECK_FALSE(intersects({0, -4.6f, -3}));
    CHECK_FALSE(intersects({0, 0, -10.6f}));
    CHECK_FALSE(intersects({0, 0, -0.4f}));

    CHECK(intersects({0, 0, 200}, math::ClipNearPlane::Ignore));
    CHECK_FALSE(intersects({4.6f, 0, 200}, math::ClipNearPlane::Ignore));
    CHECK_FALSE(intersects({0, 0, -10.6f}, math::ClipNearPlane::Ignore));

    const auto mirrored = glm::scale(glm::translate(glm::mat4(1), {5, 0, -3}), {-2, 1, 1});
    CHECK(math::IntersectsClipVolume(box, projection * mirrored));
}

TEST_CASE("Directional caster rectangle keeps filter borders and shadows from upstream", "[native][directional-light]")
{
    const math::ClipRectangle rectangle{{-0.25f, -0.5f}, {0.5f, 0.25f}};
    math::Bounds box;
    box.Include({-0.125f, -0.125f, -0.125f});
    box.Include({0.125f, 0.125f, 0.125f});
    const auto intersects = [&](const glm::vec3& position)
    {
        return math::IntersectsClipVolume(box, glm::translate(glm::mat4(1), position), math::ClipNearPlane::Ignore, rectangle);
    };

    CHECK(intersects({0.625f, 0, 0}));
    CHECK(intersects({0, -0.625f, -10}));
    CHECK_FALSE(intersects({0.63f, 0, 0}));
    CHECK_FALSE(intersects({0, -0.63f, -10}));
    CHECK_FALSE(intersects({0, 0, 1.2f}));
}

TEST_CASE("Directional caster contour clips empty corners and keeps the PCF border", "[native][directional-light]")
{
    const render::ShadowCasterContour::ClipPoints diamond{{
        {0, 0.65f}, {0.65f, 0}, {0, -0.65f}, {-0.65f, 0},
        {0, 0}, {0, 0.65f}, {0.2f, 0}, {0.2f, 0.2f}
    }};
    const auto raw = render::ShadowCasterContour::FromClipPoints(diamond, 0);
    const auto padded = render::ShadowCasterContour::FromClipPoints(diamond, 0.03f);
    REQUIRE_FALSE(padded.IsEmpty());

    math::Bounds box;
    box.Include({-0.04f, -0.04f, -0.04f});
    box.Include({0.04f, 0.04f, 0.04f});
    const auto translated = [](const glm::vec3& position) { return glm::translate(glm::mat4(1), position); };
    CHECK(padded.Intersects(box, translated({0.25f, 0.25f, -200})));
    CHECK_FALSE(padded.Intersects(box, translated({0.52f, 0.52f, -200})));
    CHECK_FALSE(raw.Intersects(box, translated({0.38f, 0.38f, 0})));
    CHECK(padded.Intersects(box, translated({0.38f, 0.38f, 0})));
    CHECK_FALSE(padded.Intersects(box, translated({0.42f, 0.42f, 0})));
    CHECK(padded.Intersects({}, translated({10, 10, 0})));

    render::ShadowCasterContour::ClipPoints collinear;
    for (size_t i = 0; i < collinear.size(); ++i) collinear[i] = glm::vec2(static_cast<f32>(i), 0);
    CHECK(render::ShadowCasterContour::FromClipPoints(collinear, 0.03f).IsEmpty());
}

TEST_CASE("Directional shadow pass rejects casters outside the rectangle or contour", "[native][gl][lighting][directional-light][engine-integration][isolated]")
{
    Isolated([]
    {
        NativeEngineFixture engine(internal::engine::PlayMode, "cascade caster rectangle", PrepareRenderResources);
        engine.Start();
        ecs::Entity sideCaster = ecs::NULL_ENTITY;
        ecs::Entity cameraEntity = ecs::NULL_ENTITY;
        ecs::Entity sun = ecs::NULL_ENTITY;
        engine.OnEngineThread([&]
        {
            ECS_WORLD(GetInternalWorld());
            cameraEntity = CreateCamera();
            auto& camera = GET(cameraEntity, render::Camera);
            camera.SetPerspective(render::Perspective);
            camera.REI_SET(SerializedField("_fov", 10.0f));
            GetEngine().SetProjectRendererSettings(GetAssetManager().CreateAsset<render::RendererSettings>());

            CreateMesh(10, render::Color::White());
            sideCaster = CreateMesh(10, render::Color::White());
            GET(sideCaster, Transform).SetLocalPosition({8, 0, 0});
            sun = CreateEntity("cascade sun");
            GetEntityManager().AddBehaviour(sun, 7320, nlohmann::json(), false);
            GET(sun, render::DirectionalLight).SetCastShadows(true);
            Refresh();
        });

        const auto nearCascadeSubmissions = [&]
        {
            engine.OnEngineThread([] { REQUIRE(std::string_view(GetProfiler().RequestCapture(1).Status) == "queued"); });
            engine.WaitForNextFrames(3);
            const auto snapshot = GetProfiler().CopySnapshot(profiling::SnapshotView::LastCapture);
            REQUIRE(snapshot.State == profiling::CaptureState::Complete);
            for (u32 index = 0; index < snapshot.MetricCount; ++index)
            {
                if (snapshot.Metrics[index].Id == profiling::markers::CASCADE_1_CASTER_SUBMISSIONS.Id)
                    return snapshot.Metrics[index].Value;
            }
            throw std::runtime_error("Missing directional cascade caster counter");
        };

        CHECK(nearCascadeSubmissions() == 1);
        engine.OnEngineThread([&]
        {
            ECS_WORLD(GetInternalWorld());
            GET(sideCaster, Transform).SetLocalPosition({0, 0, 1});
        });
        CHECK(nearCascadeSubmissions() == 2);

        engine.OnEngineThread([&]
        {
            ECS_WORLD(GetInternalWorld());
            auto& camera = GET(cameraEntity, render::Camera);
            camera.SetPerspective(render::Orthographic);
            GET(cameraEntity, Transform).SetRotation(math::Vector3(0, 0, 45));
            const auto cameraProjection = camera.GetProjectionMatrix();
            const auto halfWidth = 1.0f / std::abs(cameraProjection[0][0]);
            const auto halfHeight = 1.0f / std::abs(cameraProjection[1][1]);
            const auto corner = 0.9f * std::sqrt(0.5f) * (halfWidth + halfHeight);
            auto& transform = GET(sideCaster, Transform);
            transform.SetLocalPosition({corner, corner, 0});
            transform.SetLocalScale({0.025f, 0.025f, 1});

            render::DirectionalShadowCascades cascades;
            REQUIRE(render::BuildDirectionalShadowCascades(GET(sun, render::DirectionalLight).GetWorldDirection(), camera.GetViewMatrix(),
                cameraProjection, render::RendererSettings::Fallback().GetDirectionalShadows(), cascades));
            const auto& cascade = cascades.Projections.front();
            const auto modelToClip = cascade.WorldToLightClip * transform.CalculateWorldModelMatrix();
            const auto& bounds = GET(sideCaster, render::MeshRenderer).GetModel()->GetBounds();
            REQUIRE(math::IntersectsClipVolume(bounds, modelToClip, math::ClipNearPlane::Ignore, cascade.OrthographicCasterBounds));
        });
        CHECK(nearCascadeSubmissions() == 1);
        engine.Stop();
    }, 30000, 1024);
}

TEST_CASE("Directional light casts an orthographic shadow and ignores light position", "[native][gl][lighting][directional-light][engine-integration][isolated]")
{
    Isolated([]
    {
        NativeEngineFixture engine(internal::engine::PlayMode, "directional light", PrepareRenderResources);
        engine.Start();
        ecs::Entity camera = ecs::NULL_ENTITY;
        ecs::Entity receiver = ecs::NULL_ENTITY;
        ecs::Entity caster = ecs::NULL_ENTITY;
        ecs::Entity light = ecs::NULL_ENTITY;
        ecs::Entity second = ecs::NULL_ENTITY;
        engine.OnEngineThread([&]
        {
            camera = CreateCamera();
            receiver = CreateMesh(4, render::Color::White());
            caster = CreateMesh(0, render::Color::White());
            auto registry = GetInternalWorld()->GetRegistry();
            registry->Get<Transform>(caster).SetLocalPosition({-1.68f, 0, 2});
            registry->Get<Transform>(caster).SetLocalScale({0.26f, 0.26f, 0.26f});
            auto material = GetAssetManager().CreateAsset<render::Material>(
                GetAssetManager().GetById<render::Shader>(REI_SHADER_SIMPLE_LIT_ASSET_ID));
            material->SetColor("_Color", render::Color::White());
            material->SetFloat("_Shininess", 100000);
            material->SetDepth(true);
            registry->Get<render::MeshRenderer>(receiver).SetSharedMaterial(material);

            light = CreateEntity("sun");
            GetEntityManager().AddBehaviour(light, 7320, nlohmann::json(), false);
            registry->Get<Transform>(light).SetRotation(math::Vector3(0, 40, 0));
            auto& directional = registry->Get<render::DirectionalLight>(light);
            directional.SetStrength(1);
            directional.SetColor(render::Color::White());
            REQUIRE_FALSE(directional.GetCastShadows());
            Refresh();
        });

        const auto center = [](const std::shared_ptr<CapturedFrame>& frame)
        {
            return Pixel(*frame, frame->Width / 2, frame->Height / 2)[0];
        };
        const auto lit = center(Capture(engine));
        REQUIRE(lit > 100);
        engine.OnEngineThread([&]
        {
            GetInternalWorld()->GetRegistry()->Get<render::DirectionalLight>(light).SetCastShadows(true);
        });
        const auto shadowed = center(Capture(engine));
        REQUIRE(shadowed < lit / 2);

        engine.OnEngineThread([&]
        {
            ECS_WORLD(GetInternalWorld());
            GET(caster, render::MeshRenderer).Disable();
        });
        REQUIRE(center(Capture(engine)) == lit);
        engine.OnEngineThread([&]
        {
            ECS_WORLD(GetInternalWorld());
            GET(caster, render::MeshRenderer).Enable();
        });
        REQUIRE(center(Capture(engine)) == shadowed);

        engine.OnEngineThread([&]
        {
            auto registry = GetInternalWorld()->GetRegistry();
            registry->Get<render::MeshRenderer>(receiver).GetSharedMaterial()->SetSortingOrder(SORTING_ORDER_POST_PROCESSING + 1);
            registry->Get<render::DirectionalLight>(light).SetCastShadows(false);
        });
        const auto lateLit = center(Capture(engine));
        REQUIRE(lateLit > 100);
        engine.OnEngineThread([&]
        {
            GetInternalWorld()->GetRegistry()->Get<render::DirectionalLight>(light).SetCastShadows(true);
        });
        REQUIRE(center(Capture(engine)) < lateLit / 2);
        engine.OnEngineThread([&]
        {
            GetInternalWorld()->GetRegistry()->Get<render::MeshRenderer>(receiver).GetSharedMaterial()->SetSortingOrder(SORTING_ORDER_DEFAULT);
        });

        const auto shadowAtDepth = [&](const f32 depth)
        {
            engine.OnEngineThread([&]
            {
                auto registry = GetInternalWorld()->GetRegistry();
                registry->Get<Transform>(receiver).SetLocalPosition({0, 0, depth - 4});
                registry->Get<Transform>(caster).SetLocalPosition({-1.68f, 0, depth - 2});
            });
            return center(Capture(engine));
        };
        engine.OnEngineThread([&]
        {
            auto registry = GetInternalWorld()->GetRegistry();
            auto& perspective = registry->Get<render::Camera>(camera);
            perspective.SetPerspective(render::Perspective);
            perspective.REI_SET(SerializedField("_fov", 10.0f));
            auto& casterTransform = registry->Get<Transform>(caster);
            casterTransform.SetLocalScale({0.5f, 0.5f, 0.26f});
            const auto casterToCamera = perspective.GetProjectionMatrix() * perspective.GetViewMatrix()
                * casterTransform.CalculateWorldModelMatrix();
            const auto firstCorner = casterToCamera * glm::vec4(-2, -2, 0, 1);
            const auto side = firstCorner.x > 0 ? 1.0f : -1.0f;
            for (const auto x : {-2.0f, 2.0f})
            {
                for (const auto y : {-2.0f, 2.0f})
                {
                    const auto corner = casterToCamera * glm::vec4(x, y, 0, 1);
                    REQUIRE(side * corner.x > corner.w);
                }
            }
        });
        REQUIRE(center(Capture(engine)) < lit / 2);
        const auto fullShadow = shadowAtDepth(87);
        const auto partialShadow = shadowAtDepth(95);
        const auto outsideShadowDistance = shadowAtDepth(101);
        CAPTURE(static_cast<i32>(fullShadow), static_cast<i32>(partialShadow), static_cast<i32>(outsideShadowDistance));
        CHECK(fullShadow < partialShadow);
        CHECK(partialShadow < outsideShadowDistance);
        CHECK(outsideShadowDistance == lit);
        engine.OnEngineThread([&]
        {
            auto registry = GetInternalWorld()->GetRegistry();
            registry->Get<render::Camera>(camera).SetPerspective(render::Orthographic);
            registry->Get<Transform>(caster).SetLocalScale({0.26f, 0.26f, 0.26f});
        });
        REQUIRE(shadowAtDepth(4) == shadowed);

        const auto moveCasterAlongLight = [&](const f32 distance)
        {
            engine.OnEngineThread([&]
            {
                ECS_WORLD(GetInternalWorld());
                const auto direction = GET(light, render::DirectionalLight).GetWorldDirection();
                const auto receiverPosition = GET(receiver, Transform).GetWorldPosition();
                const auto centerOfReceiver = receiverPosition + math::Vector3(0, 0, 4);
                GET(caster, Transform).SetWorldPosition(centerOfReceiver + direction * distance);
                CHECK(glIsEnabled(GL_DEPTH_CLAMP) == GL_FALSE);
            });
            return center(Capture(engine));
        };
        CHECK(moveCasterAlongLight(-250.0f) < lit / 2);
        CHECK(moveCasterAlongLight(250.0f) == lit);
        REQUIRE(shadowAtDepth(4) == shadowed);

        engine.OnEngineThread([&]
        {
            second = CreateEntity("second sun");
            GetEntityManager().AddBehaviour(second, 7320, nlohmann::json(), false);
            auto registry = GetInternalWorld()->GetRegistry();
            registry->Get<Transform>(second).SetRotation(math::Vector3(0, -40, 0));
            auto& directional = registry->Get<render::DirectionalLight>(second);
            directional.SetStrength(3);
            directional.SetColor({1, 0, 0, 1});
            directional.SetCastShadows(true);
            Refresh();
        });
        REQUIRE(center(Capture(engine)) == shadowed);

        engine.OnEngineThread([&]
        {
            GetInternalWorld()->GetRegistry()->Get<Transform>(light).SetLocalPosition({150, 30, -70});
        });
        REQUIRE(center(Capture(engine)) == shadowed);

        engine.OnEngineThread([&]
        {
            GetInternalWorld()->GetRegistry()->Get<Transform>(light).SetRotation(math::Vector3(0, -40, 0));
        });
        REQUIRE(center(Capture(engine)) == lit);

        engine.OnEngineThread([&]
        {
            GetInternalWorld()->GetRegistry()->Get<render::DirectionalLight>(light).SetStrength(0);
        });
        REQUIRE(center(Capture(engine)) == 0);

        engine.OnEngineThread([&]
        {
            GetInternalWorld()->GetRegistry()->Get<render::DirectionalLight>(light).Disable();
        });
        REQUIRE(center(Capture(engine)) > lit);
        engine.OnEngineThread([&]
        {
            GetInternalWorld()->GetRegistry()->Get<render::DirectionalLight>(second).Disable();
        });
        REQUIRE(center(Capture(engine)) == 0);
        engine.Stop();
    }, 30000, 1024);
}

TEST_CASE("The cascade debug color follows project settings and shadow distance", "[native][gl][lighting][directional-light][engine-integration][isolated]")
{
    Isolated([]
    {
        NativeEngineFixture engine(internal::engine::PlayMode, "cascade debug", PrepareRenderResources);
        engine.Start();
        rei::assets::AssetRef<render::RendererSettings> settings;
        ecs::Entity cameraEntity = ecs::NULL_ENTITY;
        ecs::Entity receiver = ecs::NULL_ENTITY;
        engine.OnEngineThread([&]
        {
            auto registry = GetInternalWorld()->GetRegistry();
            cameraEntity = CreateCamera();
            auto& camera = registry->Get<render::Camera>(cameraEntity);
            settings = GetAssetManager().CreateAsset<render::RendererSettings>();
            REQUIRE(settings->GetDirectionalShadowCascades() == 2);
            GetEngine().SetProjectRendererSettings(settings);
            camera.SetRenderMode(DirectionalShadowCascades);

            receiver = CreateMesh(0, render::Color::White());
            registry->Get<Transform>(receiver).SetLocalPosition({0, 0, 15});
            auto material = GetAssetManager().CreateAsset<render::Material>(
                GetAssetManager().GetById<render::Shader>(REI_SHADER_SIMPLE_LIT_ASSET_ID));
            material->SetDepth(true);
            registry->Get<render::MeshRenderer>(receiver).SetSharedMaterial(material);
            const auto light = CreateEntity("sun");
            GetEntityManager().AddBehaviour(light, 7320, nlohmann::json(), false);
            registry->Get<render::DirectionalLight>(light).SetCastShadows(true);
            Refresh();
        });
        const auto center = [&]
        {
            const auto frame = Capture(engine);
            return Pixel(*frame, frame->Width / 2, frame->Height / 2);
        };
        const auto nearColor = center();
        REQUIRE(nearColor[1] > nearColor[2]);

        const auto colorAtDepth = [&](const f32 depth)
        {
            engine.OnEngineThread([&] { GetInternalWorld()->GetRegistry()->Get<Transform>(receiver).SetLocalPosition({0, 0, depth}); });
            return center();
        };
        const auto beforeBlend = colorAtDepth(22);
        const auto blend = colorAtDepth(23.84f);
        const auto nextCascade = colorAtDepth(26);
        REQUIRE(beforeBlend == nearColor);
        CHECK(nextCascade[1] < blend[1]);
        CHECK(blend[1] < beforeBlend[1]);
        CHECK(beforeBlend[2] < blend[2]);
        CHECK(blend[2] < nextCascade[2]);
        colorAtDepth(15);

        engine.OnEngineThread([&] { settings->SetDirectionalShadowCascades(99); });
        const auto secondColor = center();
        REQUIRE(secondColor[2] > secondColor[1]);

        engine.OnEngineThread([&] { settings->SetDirectionalShadowCascades(0); });
        const auto singleColor = center();
        REQUIRE(singleColor[1] > singleColor[2]);

        engine.OnEngineThread([&] { GetInternalWorld()->GetRegistry()->Get<Transform>(receiver).SetLocalPosition({0, 0, 85}); });
        const auto farColor = center();
        REQUIRE(farColor[1] > farColor[2]);

        engine.OnEngineThread([&] { settings->SetDirectionalShadowCascades(4); });
        const auto fourthColor = center();
        REQUIRE(fourthColor[2] > fourthColor[0]);
        REQUIRE(fourthColor[0] > fourthColor[1]);

        engine.OnEngineThread([&]
        {
            GetInternalWorld()->GetRegistry()->Get<render::Camera>(cameraEntity).SetPerspective(render::Perspective);
        });
        const auto fadeColor = colorAtDepth(95);
        const auto outsideColor = colorAtDepth(101);
        CHECK(fourthColor[2] > fadeColor[2]);
        CHECK(fadeColor[2] > outsideColor[2]);
        CHECK(outsideColor[0] > 0);
        CHECK(outsideColor[0] == outsideColor[1]);
        CHECK(outsideColor[1] == outsideColor[2]);

        engine.OnEngineThread([&]
        {
            settings->SetDirectionalShadowCascades(2);
            settings->REI_SET(SerializedField("_cascadeSplits2", nlohmann::json::array({50.0f})));
            settings->REI_SET(SerializedField("_directionalShadowResolution", 512));
            settings->REI_SET(SerializedField("_directionalShadowDistance", 60.0f));
            settings->REI_SET(SerializedField("_shadowDistanceFadePercent", 0.0f));
        });
        const auto customSplitColor = colorAtDepth(28);
        CHECK(customSplitColor[1] > customSplitColor[2]);
        CHECK(colorAtDepth(61) == outsideColor);
        engine.OnEngineThread([&]
        {
            settings->REI_SET(SerializedField("_cascadeSplits2", nlohmann::json::array({100.0f})));
            settings->REI_SET(SerializedField("_directionalShadowResolution", 2048));
        });
        const auto fallbackSplitColor = colorAtDepth(28);
        CHECK(fallbackSplitColor[2] > fallbackSplitColor[1]);

        const auto setMode = [&](const RenderMode mode)
        {
            engine.OnEngineThread([&]
            {
                ECS_WORLD(GetInternalWorld());
                GET(cameraEntity, render::Camera).SetRenderMode(mode);
            });
        };
        setMode(RenderMode::Shaded);
        const auto shaded = Capture(engine);
        setMode(RenderMode::DirectionalShadowCascades);
        CHECK(center() == fallbackSplitColor);
        CHECK(Capture(engine)->Pixels != shaded->Pixels);
        setMode(RenderMode::Shaded);
        CHECK(Capture(engine)->Pixels == shaded->Pixels);
        engine.Stop();
    }, 30000, 1024);
}
