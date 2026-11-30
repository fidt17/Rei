#include "pch.h"
#include "catch_amalgamated.hpp"
#include "support/NativeRenderPipelineFixture.h"
#include "Modules/Render/Lighting/LightGizmoGeometry.h"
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

TEST_CASE("Directional light casts an orthographic shadow and ignores light position", "[native][gl][lighting][directional-light][engine-integration][isolated]")
{
    Isolated([]
    {
        NativeEngineFixture engine(internal::engine::PlayMode, "directional light", PrepareRenderResources);
        engine.Start();
        ecs::Entity light = ecs::NULL_ENTITY;
        engine.OnEngineThread([&]
        {
            CreateCamera();
            const auto receiver = CreateMesh(4, render::Color::White());
            const auto caster = CreateMesh(0, render::Color::White());
            auto registry = GetInternalWorld()->GetRegistry();
            registry->Get<Transform>(caster).SetLocalPosition({-1.68f, 0, 2});
            registry->Get<Transform>(caster).SetLocalScale({0.26f, 0.26f, 0.26f});
            auto material = GetAssetManager().CreateAsset<render::Material>(
                GetAssetManager().GetById<render::Shader>(REI_SHADER_SIMPLE_LIT_ASSET_ID));
            material->SetColor("_Color", render::Color::White());
            material->SetFloat("_Shininess", 100000);
            material->SetDepth(true);
            registry->Get<render::MeshRenderer>(receiver).SetMaterial(material);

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
            GetInternalWorld()->GetRegistry()->Get<render::DirectionalLight>(light).Disable();
        });
        REQUIRE(center(Capture(engine)) == 0);
        engine.Stop();
    }, 30000, 1024);
}
