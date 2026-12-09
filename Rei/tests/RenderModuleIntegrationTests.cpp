#include "pch.h"
#include "catch_amalgamated.hpp"
#include "support/NativeRenderFixture.h"
#include "Common/Profiling/GpuTimer.h"
#include "Modules/Components/ActiveTag.h"
#include "Modules/Render/FrameMeshCollector.h"
#include "Modules/Render/FrameModelMatrices.h"
#include "Modules/Render/Modules/AmbientOcclusion/SsaoBlurPass.h"
#include "Modules/Render/Modules/AmbientOcclusion/SsaoPass.h"
#include "Modules/Render/Modules/Geometry/DepthNormalsPass.h"
#include "Modules/Render/Modules/Geometry/GeometryRenderModule.h"
#include "Modules/Render/Modules/UIRenderModule.h"
#include "Modules/Render/Modules/Lighting/LightingRenderModule.h"
#include "Modules/Render/Modules/Lighting/Shadows/Depth/ShadowCasterList.h"
#include "Modules/Render/Modules/Lighting/Shadows/Depth/ShadowDepthPass.h"
#include "Modules/Render/Modules/PostProcessingModule.h"
#include "Modules/Render/RenderScenario/DefaultRenderScenario.h"
#include "Modules/Render/Renderer.h"
#include "Modules/Resources/Serialization/BinaryReader.h"
#include "rei_behaviours/render/light/AmbientLight.h"
#include "rei_behaviours/render/light/DirectionalLight.h"
#include "rei_behaviours/render/light/PointLight.h"
#include "rei_behaviours/render/light/SpotLight.h"
#include "rei_behaviours/ui/Canvas.h"
#include "rei_behaviours/ui/Image.h"
#include "rei_behaviours/ui/RectTransform.h"
#include "rei_behaviours/ui/Text.h"
#include <thread>

using namespace rei;
using namespace rei::tests;

namespace
{
    std::shared_ptr<render::CameraModule> MakeCamera(NativeRenderFixture& fixture)
    {
        const auto entity = fixture.Scene.Entity(100);
        fixture.Scene.Add(entity, 7301, false);
        auto& camera = fixture.Scene.Registry->Get<render::Camera>(entity);
        camera.SetOutputSize(32, 32);
        auto module = std::make_shared<render::CameraModule>();
        module->SetCamera(ecs::ComponentRef<render::Camera>(fixture.Scene.Registry, entity));
        module->OnBeforeRender();
        return module;
    }

    ecs::Entity MakeCanvas(NativeRenderFixture& fixture, const i32 sceneId = 101)
    {
        const auto entity = fixture.Scene.Entity(sceneId);
        fixture.Scene.Add(entity, 7302, false);
        fixture.Scene.Registry->Get<ui::Canvas>(entity).REI_SET(SerializedField("_scaleMode", static_cast<i32>(ui::ConstantPixelSize)));
        fixture.Scene.Registry->Get<ActiveTag>(entity);
        return entity;
    }

    ecs::Entity MakeImage(NativeRenderFixture& fixture, const ecs::Entity canvas, const render::Color& color, const i32 sceneId = 102)
    {
        const auto entity = fixture.Scene.Entity(sceneId);
        fixture.Scene.Registry->Get<Transform>(entity).SetParent(canvas);
        fixture.Scene.Add(entity, 7304, false);
        fixture.Scene.Registry->Get<ui::RectTransform>(entity).GetSizeDelta() = {32, 32};
        auto& image = fixture.Scene.Registry->Get<ui::Image>(entity);
        image.Init();
        image.SetColor(color);
        fixture.Scene.Registry->Get<ActiveTag>(entity);
        return entity;
    }

    void PrepareUiDraw(NativeRenderFixture& fixture, render::FrameBuffer& target)
    {
        fixture.Scene.World->Refresh();
        fixture.Scene.World->RefreshAll();
        target.EnableBuffer(32, 32);
        glViewport(0, 0, 32, 32);
        glDisable(GL_DEPTH_TEST);
        glEnable(GL_BLEND);
        glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
        glClearColor(0, 0, 0, 1);
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    }

    f32 ReadBoundFloatUniform(const render::Shader& shader, const std::string& name)
    {
        i32 program = 0;
        glGetIntegerv(GL_CURRENT_PROGRAM, &program);
        const auto location = shader.GetLocation(name);
        REQUIRE(location >= 0);
        f32 value = 0;
        glGetUniformfv(program, location, &value);
        return value;
    }

    f32 ReadFloatUniform(const render::Shader& shader, const std::string& name)
    {
        shader.Use();
        return ReadBoundFloatUniform(shader, name);
    }

    i32 ReadPointLightCount(const render::Shader& shader)
    {
        const render::Shader::UniformBatch uniforms(shader);
        i32 program = 0;
        glGetIntegerv(GL_CURRENT_PROGRAM, &program);
        const auto location = shader.GetLocation("_PointLightsCount");
        REQUIRE(location >= 0);
        i32 value = -1;
        glGetUniformiv(program, location, &value);
        return value;
    }

    void RequireEmptyLightSlots(const render::Shader& shader, const i32 start)
    {
        const render::Shader::UniformBatch uniforms(shader);
        i32 program = 0;
        glGetIntegerv(GL_CURRENT_PROGRAM, &program);
        for (i32 i = start; i < REI_MAX_POINT_LIGHTS_COUNT; ++i)
        {
            const auto slot = "_PointLights[" + std::to_string(i) + "]";
            REQUIRE(ReadBoundFloatUniform(shader, slot + ".Strength") == 0);
            REQUIRE(ReadBoundFloatUniform(shader, slot + ".Range") == 0);
            std::array<f32, 3> position{};
            std::array<f32, 4> color{};
            const auto positionLocation = shader.GetLocation(slot + ".Position");
            const auto colorLocation = shader.GetLocation(slot + ".Color");
            REQUIRE(positionLocation >= 0);
            REQUIRE(colorLocation >= 0);
            glGetUniformfv(program, positionLocation, position.data());
            glGetUniformfv(program, colorLocation, color.data());
            REQUIRE(position == std::array<f32, 3>{0, 0, 0});
            REQUIRE(color == std::array<f32, 4>{0, 0, 0, 1});
        }
    }
}

TEST_CASE("Alpha cutoff matches geometry and handles unavailable shadow shaders", "[native][gl][shader][alpha-cutout][isolated]")
{
    IsolatedGl([]
    {
        bool cutoutShadows = true;
        SECTION("Geometry and shadow depth use the same cutoff") {}
        SECTION("An unavailable shadow shader leaves its depth clear") { cutoutShadows = false; }
        NativeRenderFixture fixture(cutoutShadows);
        const auto shader = fixture.Scene.Assets->GetById<render::Shader>(REI_SHADER_SIMPLE_LIT_CUTOUT_ASSET_ID);
        const auto texture = fixture.Scene.Assets->CreateAsset<render::Texture>(1, 1, GL_RGBA, std::vector<u8>{255, 255, 255, 128});
        render::Material material(shader);
        material.SetTexture("_MainTex", texture);
        render::Model model("test quad", render::Mesh("quad", {
            {{-0.5f, -0.5f, 0}, {0, 0, 1}, {0, 0}}, {{0.5f, -0.5f, 0}, {0, 0, 1}, {1, 0}},
            {{0.5f, 0.5f, 0}, {0, 0, 1}, {1, 1}}, {{-0.5f, 0.5f, 0}, {0, 0, 1}, {0, 1}}
        }, {0, 1, 2, 0, 2, 3}));
        model.PostLoad();
        const auto& mesh = model.GetMeshes().front();
        const glm::mat4 identity(1);
        const std::array frameMeshes{render::FrameMesh{ecs::NULL_ENTITY, model, material, identity}};
        const std::array projections{render::ShadowProjection{identity, {}, {}}};
        render::ShadowCasterList casters;
        render::ShadowDepthPass shadows(32, 1);
        render::FrameBuffer target(32, 32);

        u32 shadowRead = 0;
        glGenFramebuffers(1, &shadowRead);
        const auto readDepth = []
        {
            f32 depth = -1;
            glReadPixels(16, 16, 1, 1, GL_DEPTH_COMPONENT, GL_FLOAT, &depth);
            return depth;
        };
        for (const auto cutoff : {0.75f, 0.25f, 0.75f})
        {
            CAPTURE(cutoff);
            material.SetFloat("_AlphaCutoff", cutoff);
            const auto expectedDepth = cutoff > 0.5f ? 1.0f : 0.5f;

            target.EnableBuffer(32, 32);
            glViewport(0, 0, 32, 32);
            glEnable(GL_DEPTH_TEST);
            glDepthMask(GL_TRUE);
            constexpr f32 emptyDepth = 1.0f;
            glClearBufferfv(GL_DEPTH, 0, &emptyDepth);
            material.Use();
            shader->SetViewMatrices(identity, identity, identity);
            mesh.Render();
            CHECK(std::abs(readDepth() - expectedDepth) < 0.0001f);

            REQUIRE(shadows.Render(projections, casters.Collect(frameMeshes)));
            glBindFramebuffer(GL_READ_FRAMEBUFFER, shadowRead);
            glFramebufferTextureLayer(GL_READ_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, shadows.GetTexture(), 0, 0);
            glReadBuffer(GL_NONE);
            REQUIRE(glCheckFramebufferStatus(GL_READ_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE);
            const auto expectedShadowDepth = cutoutShadows ? expectedDepth : emptyDepth;
            CHECK(std::abs(readDepth() - expectedShadowDepth) < 0.0001f);
        }
        glDeleteFramebuffers(1, &shadowRead);
        shadows.Dispose();
    });
}

TEST_CASE("SSAO darkens near a depth step and preserves a flat plane and empty background", "[native][gl][ssao][isolated]")
{
    IsolatedGl([]
    {
        NativeRenderFixture fixture;
        const auto camera = MakeCamera(fixture);
        render::SsaoPass pass;
        constexpr i32 size = 96;
        camera->GetCamera().Get().SetOutputSize(size, size);
        std::vector<f32> depth(size * size);
        std::vector<glm::vec4> normals(size * size, {0, 0, 1, 1});
        std::vector<u8> mask(size * size);
        std::array<u32, 2> textures{};
        glGenTextures(static_cast<i32>(textures.size()), textures.data());

        const auto bindTexture = [&](const u32 texture)
        {
            glBindTexture(GL_TEXTURE_2D, texture);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        };

        for (const auto projection : {render::Orthographic, render::Perspective})
        {
            camera->GetCamera().Get().SetPerspective(projection);
            camera->OnBeforeRender();
            const auto projectDepth = [&](const f32 z)
            {
                const auto clip = camera->GetProjectionMatrix() * glm::vec4(0, 0, z, 1);
                return clip.z / clip.w * 0.5f + 0.5f;
            };
            const auto draw = [&](const f32 foregroundZ)
            {
                const auto nearDepth = projectDepth(foregroundZ);
                const auto farDepth = projectDepth(-4.0f);
                for (i32 y = 0; y < size; ++y)
                {
                    for (i32 x = 0; x < size; ++x)
                    {
                        const auto index = y * size + x;
                        depth[index] = y < 8 ? 1.0f : x < size / 2 ? nearDepth : farDepth;
                        normals[index].a = y < 8 ? 0.0f : 1.0f;
                    }
                }

                bindTexture(textures[0]);
                glTexImage2D(GL_TEXTURE_2D, 0, GL_R32F, size, size, 0, GL_RED, GL_FLOAT, depth.data());
                bindTexture(textures[1]);
                glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA32F, size, size, 0, GL_RGBA, GL_FLOAT, normals.data());
                REQUIRE(pass.Render(textures[0], textures[1], *camera));
                glBindTexture(GL_TEXTURE_2D, pass.GetTexture());
                glGetTexImage(GL_TEXTURE_2D, 0, GL_RED, GL_UNSIGNED_BYTE, mask.data());
            };

            draw(-3.7f);
            bool foundContact = false;
            for (i32 y = 32; y < 48; ++y)
                for (i32 x = size / 2; x < size / 2 + 4; ++x)
                    foundContact |= mask[y * size + x] < 245;
            CHECK(foundContact);
            CHECK(mask[48 * size + 80] == 255);
            CHECK(mask[2 * size + 48] == 255);

            draw(-2.0f);
            CHECK(mask[40 * size + size / 2] == 255);
        }
        CHECK(glGetError() == GL_NO_ERROR);
        glDeleteTextures(static_cast<i32>(textures.size()), textures.data());
    });
}

TEST_CASE("SSAO blur smooths a surface while preserving depth and normal boundaries", "[native][gl][ssao][isolated]")
{
    IsolatedGl([]
    {
        NativeRenderFixture fixture;
        const auto camera = MakeCamera(fixture);
        render::SsaoBlurPass pass;
        constexpr i32 size = 96;
        camera->GetCamera().Get().SetOutputSize(size, size);
        camera->GetCamera().Get().SetPerspective(render::Perspective);
        camera->OnBeforeRender();
        const auto projectDepth = [&](const f32 z)
        {
            const auto clip = camera->GetProjectionMatrix() * glm::vec4(0, 0, z, 1);
            return clip.z / clip.w * 0.5f + 0.5f;
        };

        std::vector<f32> depth(size * size, projectDepth(-3.0f));
        std::vector<glm::vec4> normals(size * size, {0, 0, 1, 1});
        std::vector<u8> raw(size * size);
        for (i32 y = 0; y < size; ++y)
        {
            for (i32 x = 0; x < size; ++x)
            {
                const auto index = y * size + x;
                if (x < 32) depth[index] = projectDepth(-4.0f);
                if (x >= 64) normals[index] = {1, 0, 0, 1};
                if (y < 16) normals[index].a = 0.0f;
                raw[index] = y < 16 ? 0 : x < 32 || x >= 64 ? 240 : ((x + y) % 2 == 0 ? 40 : 120);
            }
        }

        std::array<u32, 3> textures{};
        glGenTextures(static_cast<i32>(textures.size()), textures.data());
        const auto upload = [&](const u32 texture, const i32 internalFormat, const u32 format, const u32 type, const void* pixels)
        {
            glBindTexture(GL_TEXTURE_2D, texture);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
            glTexImage2D(GL_TEXTURE_2D, 0, internalFormat, size, size, 0, format, type, pixels);
        };
        upload(textures[0], GL_R8, GL_RED, GL_UNSIGNED_BYTE, raw.data());
        upload(textures[1], GL_R32F, GL_RED, GL_FLOAT, depth.data());
        upload(textures[2], GL_RGBA32F, GL_RGBA, GL_FLOAT, normals.data());

        REQUIRE(pass.Render(textures[0], textures[1], textures[2], *camera));
        glBindTexture(GL_TEXTURE_2D, pass.GetTexture());
        std::vector<u8> filtered(size * size);
        glGetTexImage(GL_TEXTURE_2D, 0, GL_RED, GL_UNSIGNED_BYTE, filtered.data());
        const auto pixel = [&](const i32 x, const i32 y) { return filtered[y * size + x]; };

        CHECK(std::abs(pixel(48, 48) - 80) <= 4);
        CHECK(std::abs(pixel(48, 49) - 80) <= 4);
        CHECK(std::abs(pixel(32, 48) - 80) <= 4);
        CHECK(std::abs(pixel(63, 48) - 80) <= 4);
        CHECK(pixel(31, 48) == 240);
        CHECK(pixel(64, 48) == 240);
        CHECK(pixel(48, 15) == 255);
        CHECK(std::abs(pixel(48, 16) - 80) <= 4);
        CHECK(glGetError() == GL_NO_ERROR);
        glDeleteTextures(static_cast<i32>(textures.size()), textures.data());
    });
}

TEST_CASE("Camera buffer pass preserves signed view normals and cutout depth", "[native][gl][camera-buffers][isolated]")
{
    IsolatedGl([]
    {
        NativeRenderFixture fixture;
        const auto camera = MakeCamera(fixture);
        camera->GetCamera().Get().SetPerspective(render::Perspective);
        camera->OnBeforeRender();

        const auto litShader = fixture.Scene.Assets->GetById<render::Shader>(REI_SHADER_SIMPLE_LIT_CUTOUT_ASSET_ID);
        const auto alphaShader = fixture.Scene.Assets->GetById<render::Shader>(REI_SHADER_SIMPLE_LIT_ASSET_ID);
        const auto texture = fixture.Scene.Assets->CreateAsset<render::Texture>(1, 1, GL_RGBA, std::vector<u8>{255, 255, 255, 128});
        render::Material cutout(litShader);
        cutout.SetTexture("_MainTex", texture);
        cutout.SetFloat("_AlphaCutoff", 0.25f);
        const render::Material alpha(alphaShader);

        const glm::vec3 normal{-0.6f, 0.0f, -0.8f};
        render::Model model("camera buffer quad", render::Mesh("quad", {
            {{-1, -1, 0}, normal, {0, 0}}, {{1, -1, 0}, normal, {1, 0}},
            {{1, 1, 0}, normal, {1, 1}}, {{-1, 1, 0}, normal, {0, 1}}
        }, {0, 1, 2, 0, 2, 3}));
        model.PostLoad();
        glm::mat4 nearTransform(1);
        nearTransform[3].z = 3.0f;
        glm::mat4 farTransform(1);
        farTransform[3].z = 4.0f;
        const std::array meshes{
            render::FrameMesh{ecs::NULL_ENTITY, model, alpha, nearTransform},
            render::FrameMesh{ecs::NULL_ENTITY, model, cutout, farTransform}
        };

        render::DepthNormalsPass pass;
        u32 readTarget = 0;
        glGenFramebuffers(1, &readTarget);
        glBindFramebuffer(GL_READ_FRAMEBUFFER, readTarget);

        const auto read = [&]
        {
            REQUIRE(pass.Render(meshes, *camera));
            glFramebufferTexture2D(GL_READ_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D, pass.GetDepthTexture(), 0);
            glFramebufferTexture2D(GL_READ_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, pass.GetNormalTexture(), 0);
            glReadBuffer(GL_COLOR_ATTACHMENT0);
            REQUIRE(glCheckFramebufferStatus(GL_READ_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE);
            std::array<f32, 4> rgba{};
            f32 depth = -1;
            glReadPixels(16, 16, 1, 1, GL_RGBA, GL_FLOAT, rgba.data());
            glReadPixels(16, 16, 1, 1, GL_DEPTH_COMPONENT, GL_FLOAT, &depth);
            return std::pair{rgba, depth};
        };

        const auto [rgba, depth] = read();
        const auto clip = camera->GetProjectionMatrix() * camera->GetViewMatrix() * farTransform[3];
        const auto normalInView = glm::mat3(camera->GetViewMatrix()) * normal;
        CHECK(std::abs(depth - (clip.z / clip.w * 0.5f + 0.5f)) < 0.0001f);
        for (int axis = 0; axis < 3; ++axis) CHECK(std::abs(rgba[axis] - normalInView[axis]) < 0.001f);
        CHECK(rgba[3] == 1.0f);

        cutout.SetFloat("_AlphaCutoff", 0.75f);
        const auto [clearNormals, clearDepth] = read();
        CHECK(clearDepth == 1.0f);
        CHECK(clearNormals == std::array<f32, 4>{});
        CHECK(glGetError() == GL_NO_ERROR);
        glDeleteFramebuffers(1, &readTarget);
    });
}

TEST_CASE("MESH_SHADER01 custom shader opts into mesh instancing and preserves normal rendering", "[native][gl][shader][mesh-instancing][isolated]")
{
    IsolatedGl([]
    {
        NativeRenderFixture fixture;

        std::string header;
        bool supportsInstancing = false;
        SECTION("Opt-in with a UTF-8 BOM and CRLF")
        {
            header = "\xEF\xBB\xBF\r\n  #pragma rei mesh_instancing \r\n";
            supportsInstancing = true;
        }
        SECTION("Commented declaration")
        {
            header = "// #pragma rei mesh_instancing\n";
        }
        SECTION("Instanced variant fails to compile")
        {
            header = "#pragma rei mesh_instancing\n#ifdef REI_MESH_INSTANCING\n#error Invalid variant\n#endif\n";
        }

        const auto source = header + R"(
#ifdef VERTEX
void main() { REI_CalculateFragPosAndNormal(); }
#endif
#ifdef FRAGMENT
uniform vec4 tint;
void main() { FragColor = tint; }
#endif
)";
        const auto path = fixture.Scene.Files.Write("custom-shader.bin", RenderTextBytes(source));
        resources::BinaryReader reader(path.string());
        render::Shader shader(reader);
        shader.PostLoad();

        const auto* variant = shader.GetMeshInstancedVariant();
        REQUIRE((variant != nullptr) == supportsInstancing);
        CHECK(shader.GetMeshInstancedVariant() == variant);

        render::Model model("test quad", render::Mesh("quad", {
            {{-0.25f, -0.5f, 0}, {0, 0, 1}, {}}, {{0.25f, -0.5f, 0}, {0, 0, 1}, {}},
            {{0.25f, 0.5f, 0}, {0, 0, 1}, {}}, {{-0.25f, 0.5f, 0}, {0, 0, 1}, {}}
        }, {0, 1, 2, 0, 2, 3}));
        model.PostLoad();
        const auto& mesh = model.GetMeshes().front();
        const glm::mat4 identity(1);
        std::array transforms{identity, identity};
        transforms[0][3].x = -0.5f;
        transforms[1][3].x = 0.5f;

        render::FrameBuffer target(32, 32);
        target.EnableBuffer(32, 32);
        glViewport(0, 0, 32, 32);
        constexpr std::array<f32, 4> background{0, 0, 0, 1};
        glClearBufferfv(GL_COLOR, 0, background.data());
        shader.SetColor("tint", render::Color::Red());
        for (const auto& transform : transforms)
        {
            shader.SetViewMatrices(identity, identity, transform);
            mesh.Render();
        }

        RequirePixel(ReadPixel(8, 16), {255, 0, 0, 255});
        RequirePixel(ReadPixel(16, 16), {0, 0, 0, 255});
        RequirePixel(ReadPixel(24, 16), {255, 0, 0, 255});
        if (variant == nullptr) return;

        const auto capture = []
        {
            std::array<u8, 32 * 32 * 4> pixels{};
            glReadPixels(0, 0, 32, 32, GL_RGBA, GL_UNSIGNED_BYTE, pixels.data());
            return pixels;
        };
        const auto ordinaryPixels = capture();
        glClearBufferfv(GL_COLOR, 0, background.data());
        variant->SetViewMatrices(identity, identity, identity);
        variant->SetColor("tint", render::Color::Red());
        mesh.UploadInstances(transforms);
        mesh.RenderUploadedInstances(0, transforms.size());
        CHECK(capture() == ordinaryPixels);

        auto clone = render::Shader::CreateInstanceFrom(shader);
        REQUIRE(clone.GetMeshInstancedVariant() != nullptr);
    });
}

TEST_CASE("MESH_BLEND01 a custom shader controls geometry blending and batch eligibility", "[native][gl][shader][mesh-batching][isolated]")
{
    IsolatedGl([]
    {
        NativeRenderFixture fixture;
        const auto camera = MakeCamera(fixture);
        camera->GetCamera().Get().SetPerspective(render::Orthographic);
        camera->OnBeforeRender();
        render::LightingRenderModule lighting(camera);
        lighting.OnBeforeRender(render::RendererSettings::Fallback());
        render::FrameModelMatrices matrices;
        render::GeometryRenderModule geometry(*camera, lighting, matrices);

        const auto makeShader = [&](const std::string& name, const std::string& header)
        {
            const auto source = header + R"(
#ifdef VERTEX
void main() { REI_CalculateFragPosAndNormal(); }
#endif
#ifdef FRAGMENT
uniform vec4 tint;
void main() { FragColor = tint; }
#endif
)";
            const auto path = fixture.Scene.Files.Write(name + ".bin", RenderTextBytes(source));
            resources::BinaryReader reader(path.string());
            return fixture.Scene.Assets->CreateAsset<render::Shader>(render::Shader(reader));
        };
        const auto opaqueShader = makeShader("opaque", "// Shader header\n#pragma rei blend opaque\n#pragma rei mesh_instancing\n");
        const auto alphaShader = makeShader("alpha", "#pragma rei mesh_instancing\n#pragma rei blend alpha\n");
        render::Material opaque(opaqueShader);
        render::Material alpha(alphaShader);
        opaque.SetColor("tint", {1, 0, 0, 0.5f});
        alpha.SetColor("tint", {0, 1, 0, 0.5f});
        CHECK(opaque.SupportsMeshInstancing());
        CHECK_FALSE(alpha.SupportsMeshInstancing());
        opaque.SetDepth(false);
        CHECK_FALSE(opaque.SupportsMeshInstancing());
        opaque.SetDepth(true);

        auto clone = render::Shader::CreateInstanceFrom(*opaqueShader.Get());
        CHECK(clone.GetBlendMode() == render::ShaderBlendMode::Opaque);
        REQUIRE(opaqueShader->GetMeshInstancedVariant() != nullptr);
        CHECK(opaqueShader->GetMeshInstancedVariant()->GetBlendMode() == render::ShaderBlendMode::Opaque);

        render::Model model("test quad", render::Mesh("quad", {
            {{-0.15f, -0.5f, 0}, {}, {}}, {{0.15f, -0.5f, 0}, {}, {}},
            {{0.15f, 0.5f, 0}, {}, {}}, {{-0.15f, 0.5f, 0}, {}, {}}
        }, {0, 1, 2, 0, 2, 3}));
        model.PostLoad();

        const auto at = [&](const render::Material& material, const f32 x)
        {
            glm::mat4 transform(1);
            transform[0][0] = 4;
            transform[1][1] = 4;
            transform[3] = glm::vec4(4 * x, 0, 4, 1);
            return render::FrameMesh{ecs::NULL_ENTITY, model, material, transform};
        };
        const std::array meshes{at(opaque, -0.75f), at(opaque, -0.375f), at(opaque, 0), at(alpha, 0.5f)};

        render::FrameBuffer target(32, 32, render::FrameBufferFormat::LinearHdr);
        target.EnableBuffer(32, 32);
        glViewport(0, 0, 32, 32);
        glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
        glEnable(GL_BLEND);
        constexpr std::array<f32, 4> background{0, 0, 0, 1};
        glClearBufferfv(GL_COLOR, 0, background.data());
        glClear(GL_DEPTH_BUFFER_BIT);
        geometry.RenderScene(meshes, 0, SORTING_ORDER_POST_PROCESSING - 1);
        RequirePixel(ReadPixel(4, 16), {255, 0, 0, 128});
        RequirePixel(ReadPixel(16, 16), {255, 0, 0, 128});
        RequirePixel(ReadPixel(24, 16), {0, 128, 0, 191});

        glClearBufferfv(GL_COLOR, 0, background.data());
        glClear(GL_DEPTH_BUFFER_BIT);
        geometry.RenderScene(std::span(meshes).first(1), 0, SORTING_ORDER_POST_PROCESSING - 1);
        RequirePixel(ReadPixel(4, 16), {255, 0, 0, 128});
        CHECK(glIsEnabled(GL_BLEND) == GL_TRUE);
        lighting.OnAfterRender();
    });
}

TEST_CASE("MESH_FRUSTUM01 camera culls mesh submissions while retaining geometry at the frame edge", "[native][gl][render][frustum-culling][isolated]")
{
    IsolatedGl([]
    {
        NativeRenderFixture fixture;
        const auto camera = MakeCamera(fixture);
        SECTION("Orthographic") { camera->GetCamera().Get().SetPerspective(render::Orthographic); }
        SECTION("Perspective") { camera->GetCamera().Get().SetPerspective(render::Perspective); }
        camera->OnBeforeRender();
        render::LightingRenderModule lighting(camera);
        lighting.OnBeforeRender(render::RendererSettings::Fallback());
        render::FrameModelMatrices matrices;
        render::GeometryRenderModule geometry(*camera, lighting, matrices);

        const auto source = RenderTextBytes(R"(
#pragma rei blend opaque
#ifdef VERTEX
void main() { REI_CalculateFragPosAndNormal(); }
#endif
#ifdef FRAGMENT
void main() { FragColor = vec4(1.0, 0.0, 0.0, 1.0); }
#endif
)");
        const auto path = fixture.Scene.Files.Write("frustum-shader.bin", source);
        resources::BinaryReader reader(path.string());
        const auto shader = fixture.Scene.Assets->CreateAsset<render::Shader>(render::Shader(reader));
        const render::Material material(shader);
        render::Model model("test quad", render::Mesh("quad", {
            {{-0.5f, -0.5f, 0}, {}, {}}, {{0.5f, -0.5f, 0}, {}, {}},
            {{0.5f, 0.5f, 0}, {}, {}}, {{-0.5f, 0.5f, 0}, {}, {}}
        }, {0, 1, 2, 0, 2, 3}));
        model.PostLoad();

        const auto at = [&](const f32 x, const f32 z)
        {
            auto transform = glm::mat4(1);
            transform[3] = glm::vec4(x, 0, z, 1);
            return render::FrameMesh{ecs::NULL_ENTITY, model, material, transform};
        };
        const bool orthographic = camera->GetCamera().Get().GetPerspective() == render::Orthographic;
        const f32 edge = orthographic ? 4.0f : 4.0f / camera->GetProjectionMatrix()[1][1];
        const std::array meshes{at(0, 4), at(edge, 4), at(15, 4), at(0, -4), at(0, 2000)};

        render::FrameBuffer target(32, 32, render::FrameBufferFormat::LinearHdr);
        target.EnableBuffer(32, 32);
        glViewport(0, 0, 32, 32);
        glClearColor(0, 0, 0, 1);
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

        profiling::ProfilingService profiler;
        REQUIRE(profiler.Register(profiling::markers::ALL));
        REQUIRE(std::string_view(profiler.RequestCapture(1).Status) == "queued");
        profiler.BeginFrame();
        geometry.RenderScene(meshes, 0, SORTING_ORDER_POST_PROCESSING - 1);
        profiler.EndFrame();
        profiler.BeginFrame();
        profiler.EndFrame();

        const auto snapshot = profiler.CopySnapshot(profiling::SnapshotView::LastCapture);
        REQUIRE(snapshot.SampleFrames == 1);
        const auto metrics = std::span(snapshot.Metrics).first(snapshot.MetricCount);
        const auto count = [&](const profiling::Descriptor descriptor)
        {
            const auto metric = std::ranges::find(metrics, descriptor.Id, &profiling::Metric::Id);
            REQUIRE(metric != metrics.end());
            return metric->Value;
        };
        CHECK(count(profiling::markers::GEOMETRY_VISIBLE_MESHES) == 2);
        CHECK(count(profiling::markers::GEOMETRY_CULLED_MESHES) == 3);
        CHECK(count(profiling::markers::DRAW_CALLS) == 2);
        RequirePixel(ReadPixel(16, 16), {255, 0, 0, 255});
        RequirePixel(ReadPixel(31, 16), {255, 0, 0, 255});
        CHECK(glGetError() == GL_NO_ERROR);
        lighting.OnAfterRender();
    });
}

TEST_CASE("RENDER01 UI module renders Image color through actual material and shader", "[native][coverage][coverage-remaining][gl][ui-render][isolated]")
{
    IsolatedGl([]
    {
        NativeRenderFixture fixture;
        auto camera = MakeCamera(fixture);
        const auto canvas = MakeCanvas(fixture);
        MakeImage(fixture, canvas, render::Color(1, 0, 0, 1));
        render::UIRenderModule module(camera);
        module.Setup();
        render::FrameBuffer target(32, 32);
        PrepareUiDraw(fixture, target);
        module.Render();
        RequirePixel(ReadPixel(), {255, 0, 0, 255});
        REQUIRE(glGetError() == GL_NO_ERROR);
    });
}

TEST_CASE("RENDER02 sibling UI order and reordering change visible top Image", "[native][coverage][coverage-remaining][gl][ui-render][isolated]")
{
    IsolatedGl([]
    {
        NativeRenderFixture fixture;
        auto camera = MakeCamera(fixture);
        const auto canvas = MakeCanvas(fixture);
        const auto red = MakeImage(fixture, canvas, render::Color(1, 0, 0, 1), 102);
        const auto green = MakeImage(fixture, canvas, render::Color(0, 1, 0, 1), 103);
        render::UIRenderModule module(camera);
        module.Setup();
        render::FrameBuffer target(32, 32);
        PrepareUiDraw(fixture, target);
        module.Render();
        RequirePixel(ReadPixel(), {0, 255, 0, 255});
        fixture.Scene.Registry->Get<Transform>(red).SetChildOrder(1);
        PrepareUiDraw(fixture, target);
        module.Render();
        RequirePixel(ReadPixel(), {255, 0, 0, 255});
        REQUIRE(fixture.Scene.Registry->Get<Transform>(green).GetChildOrder() == 0);
    });
}

TEST_CASE("RENDER03 nested Canvas Image alpha contributes once to framebuffer", "[native][coverage][coverage-remaining][gl][ui-render][isolated]")
{
    IsolatedGl([]
    {
        NativeRenderFixture fixture;
        auto camera = MakeCamera(fixture);
        const auto outer = MakeCanvas(fixture, 101);
        const auto inner = MakeCanvas(fixture, 102);
        fixture.Scene.Registry->Get<Transform>(inner).SetParent(outer);
        MakeImage(fixture, inner, render::Color(1, 0, 0, 0.5f), 103);
        render::UIRenderModule module(camera);
        module.Setup();
        render::FrameBuffer target(32, 32);
        PrepareUiDraw(fixture, target);
        module.Render();
        const auto pixel = ReadPixel();
        INFO("Linear alpha blending: duplicate canvas traversal gives sRGB red 225; one image gives 188");
        REQUIRE(std::abs(static_cast<i32>(pixel[0]) - 188) <= 1);
        REQUIRE(pixel[1] == 0);
        REQUIRE(pixel[2] == 0);
    });
}

TEST_CASE("RENDER04 UI disable event and Image disable suppress pixels", "[native][coverage][coverage-remaining][gl][ui-render][isolated]")
{
    IsolatedGl([]
    {
        NativeRenderFixture fixture;
        auto camera = MakeCamera(fixture);
        const auto canvas = MakeCanvas(fixture);
        const auto image = MakeImage(fixture, canvas, render::Color(1, 0, 0, 1));
        render::UIRenderModule module(camera);
        module.Setup();
        render::FrameBuffer target(32, 32);
        SECTION("module") { fixture.Relay->UiRenderingEnabledReceivedEvent(false); }
        SECTION("image") { fixture.Scene.Registry->Get<ui::Image>(image).Disable(); }
        PrepareUiDraw(fixture, target);
        module.Render();
        RequirePixel(ReadPixel(), {0, 0, 0, 255});
    });
}

TEST_CASE("RENDER05 inactive Canvas ancestor suppresses nested active Image pixels", "[native][coverage][coverage-remaining][gl][ui-render][isolated][proposed-policy]")
{
    IsolatedGl([]
    {
        NativeRenderFixture fixture;
        auto camera = MakeCamera(fixture);
        const auto outer = MakeCanvas(fixture, 101);
        const auto inner = MakeCanvas(fixture, 102);
        fixture.Scene.Registry->Get<Transform>(inner).SetParent(outer);
        MakeImage(fixture, inner, render::Color(1, 0, 0, 1), 103);
        fixture.Scene.Registry->Del<ActiveTag>(outer);
        render::UIRenderModule module(camera);
        module.Setup();
        render::FrameBuffer target(32, 32);
        PrepareUiDraw(fixture, target);
        module.Render();
        RequirePixel(ReadPixel(), {0, 0, 0, 255});
    });
}

TEST_CASE("RENDER06 actual text glyph atlas produces pixels and whitespace produces none", "[native][coverage][coverage-remaining][gl][ui-render][font][isolated][proposed-policy]")
{
    IsolatedGl([]
    {
        NativeRenderFixture fixture;
        auto camera = MakeCamera(fixture);
        const auto canvas = MakeCanvas(fixture);
        const auto entity = fixture.Scene.Entity(102);
        fixture.Scene.Registry->Get<Transform>(entity).SetParent(canvas);
        fixture.Scene.Add(entity, 7305, false);
        auto& text = fixture.Scene.Registry->Get<ui::Text>(entity);
        text.LoadAssets(*fixture.Scene.Assets);
        text.SetSize(24);
        text.SetValue("A");
        fixture.Scene.Registry->Get<ui::RectTransform>(entity).GetSizeDelta() = {32, 32};
        fixture.Scene.Registry->Get<ActiveTag>(entity);
        render::UIRenderModule module(camera);
        module.Setup();
        render::FrameBuffer target(32, 32);
        const auto whitePixels = [&]
        {
            std::array<u8, 32 * 32 * 4> pixels{};
            glReadPixels(0, 0, 32, 32, GL_RGBA, GL_UNSIGNED_BYTE, pixels.data());
            i32 count = 0;
            for (u32 i = 0; i < pixels.size(); i += 4) if (pixels[i] != 0) ++count;
            return count;
        };
        PrepareUiDraw(fixture, target);
        module.Render();
        REQUIRE(whitePixels() > 10);
        text.SetValue(" \t\n");
        PrepareUiDraw(fixture, target);
        module.Render();
        REQUIRE(whitePixels() == 0);
        REQUIRE(glGetError() == GL_NO_ERROR);
    });
}

TEST_CASE("RENDER07 removed point lights reset stale shader strengths on next render", "[native][coverage][coverage-remaining][gl][lighting][isolated]")
{
    IsolatedGl([]
    {
        NativeRenderFixture fixture;
        auto camera = MakeCamera(fixture);
        auto shader = fixture.Scene.Assets->GetById<render::Shader>(REI_SHADER_SIMPLE_LIT_ASSET_ID);
        render::LightingRenderModule lighting(camera);
        const auto entity = fixture.Scene.Entity(101);
        fixture.Scene.Add(entity, 7306, false);
        fixture.Scene.Registry->Get<ActiveTag>(entity);
        fixture.Scene.Registry->Get<render::PointLight>(entity).SetStrength(0.75f);
        fixture.Scene.World->Refresh();
        lighting.OnBeforeRender();
        lighting.SetLightValues(*shader.Get());
        REQUIRE(ReadFloatUniform(*shader.Get(), "_PointLights[0].Strength") == 0.75f);
        fixture.Scene.Registry->Del<render::PointLight>(entity);
        fixture.Scene.World->Refresh();
        lighting.OnBeforeRender();
        lighting.SetLightValues(*shader.Get());
        REQUIRE(ReadFloatUniform(*shader.Get(), "_PointLights[0].Strength") == 0.0f);
    });
}

TEST_CASE("RENDER08 all eight point-light shader slots receive distinct native strengths", "[native][coverage][coverage-remaining][gl][lighting][isolated]")
{
    IsolatedGl([]
    {
        NativeRenderFixture fixture;
        render::RendererSettings projectSettings;
        projectSettings.SetMaxPointLights(8);
        auto camera = MakeCamera(fixture);
        auto shader = fixture.Scene.Assets->GetById<render::Shader>(REI_SHADER_SIMPLE_LIT_ASSET_ID);
        render::LightingRenderModule lighting(camera);
        for (i32 i = 0; i < REI_MAX_POINT_LIGHTS_COUNT; ++i)
        {
            const auto entity = fixture.Scene.Entity(101 + i);
            fixture.Scene.Add(entity, 7306, false);
            fixture.Scene.Registry->Get<ActiveTag>(entity);
            fixture.Scene.Registry->Get<render::PointLight>(entity).SetStrength(0.1f * static_cast<f32>(i + 1));
        }
        fixture.Scene.World->Refresh();
        lighting.OnBeforeRender(projectSettings);
        lighting.SetLightValues(*shader.Get());
        for (i32 i = 0; i < REI_MAX_POINT_LIGHTS_COUNT; ++i) REQUIRE(ReadFloatUniform(*shader.Get(), "_PointLights[" + std::to_string(i) + "].Strength") == 0.1f * static_cast<f32>(i + 1));
        REQUIRE(shader->GetLocation("_PointLights[8].Strength") == -1);
        REQUIRE(glGetError() == GL_NO_ERROR);
    });
}

TEST_CASE("RENDER12 removed ambient light resets native shader strength", "[native][coverage][coverage-remaining][gl][lighting][isolated]")
{
    IsolatedGl([]
    {
        NativeRenderFixture fixture;
        auto camera = MakeCamera(fixture);
        auto shader = fixture.Scene.Assets->GetById<render::Shader>(REI_SHADER_SIMPLE_LIT_ASSET_ID);
        render::LightingRenderModule lighting(camera);
        const auto entity = fixture.Scene.Entity(101);
        fixture.Scene.Add(entity, 7307, false);
        fixture.Scene.Registry->Get<ActiveTag>(entity);
        fixture.Scene.Registry->Get<render::AmbientLight>(entity).REI_SET(SerializedField("_strength", 0.5f));
        fixture.Scene.World->Refresh();
        lighting.OnBeforeRender();
        lighting.SetLightValues(*shader.Get());
        REQUIRE(ReadFloatUniform(*shader.Get(), "_AmbientLight.Strength") == 0.5f);
        fixture.Scene.Registry->Del<render::AmbientLight>(entity);
        fixture.Scene.World->Refresh();
        lighting.OnBeforeRender();
        lighting.SetLightValues(*shader.Get());
        REQUIRE(ReadFloatUniform(*shader.Get(), "_AmbientLight.Strength") == 0.0f);
    });
}

TEST_CASE("RENDER13 disabled point light contributes zero native shader strength", "[native][coverage][coverage-remaining][gl][lighting][isolated]")
{
    IsolatedGl([]
    {
        NativeRenderFixture fixture;
        auto camera = MakeCamera(fixture);
        auto shader = fixture.Scene.Assets->GetById<render::Shader>(REI_SHADER_SIMPLE_LIT_ASSET_ID);
        render::LightingRenderModule lighting(camera);
        const auto entity = fixture.Scene.Entity(101);
        fixture.Scene.Add(entity, 7306, false);
        fixture.Scene.Registry->Get<ActiveTag>(entity);
        fixture.Scene.Registry->Get<render::PointLight>(entity).SetStrength(0.75f);
        fixture.Scene.Registry->Get<render::PointLight>(entity).Disable();
        fixture.Scene.World->Refresh();
        lighting.OnBeforeRender();
        lighting.SetLightValues(*shader.Get());
        REQUIRE(ReadFloatUniform(*shader.Get(), "_PointLights[0].Strength") == 0.0f);
    });
}

TEST_CASE("RENDER14 point light count caps at eight and clears every unused native slot", "[native][gl][lighting][isolated]")
{
    IsolatedGl([]
    {
        NativeRenderFixture fixture;
        render::RendererSettings projectSettings;
        projectSettings.SetMaxPointLights(8);
        render::LightingRenderModule lighting(MakeCamera(fixture));
        auto shader = fixture.Scene.Assets->GetById<render::Shader>(REI_SHADER_SIMPLE_LIT_ASSET_ID);
        std::vector<ecs::Entity> lights(9, ecs::NULL_ENTITY);
        const auto verify = [&](const i32 expected)
        {
            fixture.Scene.World->Refresh();
            lighting.OnBeforeRender(projectSettings);
            lighting.SetLightValues(*shader.Get());
            REQUIRE(ReadPointLightCount(*shader.Get()) == expected);
            RequireEmptyLightSlots(*shader.Get(), expected);
            REQUIRE(glGetError() == GL_NO_ERROR);
        };
        verify(0);
        for (i32 i = 0; i < 9; ++i)
        {
            lights[i] = fixture.Scene.Entity(101 + i);
            fixture.Scene.Add(lights[i], 7306, false);
            fixture.Scene.Registry->Get<ActiveTag>(lights[i]);
            fixture.Scene.Registry->Get<Transform>(lights[i]).SetLocalPosition({1, 2, 3});
            auto& light = fixture.Scene.Registry->Get<render::PointLight>(lights[i]);
            light.SetStrength(0.25f);
            light.SetColor(render::Color::Red());
            verify(std::min(i + 1, 8));
        }
        REQUIRE(shader->GetLocation("_PointLights[8].Strength") == -1);

        projectSettings.SetMaxPointLights(1);
        verify(1);
        projectSettings.SetMaxPointLights(0);
        verify(0);

        shader->SetFloat("_PointLights[7].Strength", 0.5f);
        REQUIRE(ReadBoundFloatUniform(*shader.Get(), "_PointLights[7].Strength") == 0.5f);
        verify(0);
        {
            const render::Shader::UniformBatch writes(*shader.Get(), true, render::Shader::UniformBatch::UploadPolicy::Changed);
            shader->SetFloat("_PointLights[7].Range", 2.0f);
        }
        REQUIRE(ReadBoundFloatUniform(*shader.Get(), "_PointLights[7].Range") == 2.0f);
        verify(0);

        shader->Use();
        glUniform1f(shader->GetLocation("_PointLights[7].Strength"), 1.0f);
        REQUIRE(ReadBoundFloatUniform(*shader.Get(), "_PointLights[7].Strength") == 1.0f);
        verify(0);

        glUniform1f(shader->GetLocation("_PointLights[7].Strength"), 1.0f);
        render::Shader::InvalidateProgramBinding();
        verify(0);

        projectSettings.SetMaxPointLights(8);
        verify(8);
        for (i32 i = 8; i >= 0; --i)
        {
            fixture.Scene.Registry->Del<render::PointLight>(lights[i]);
            verify(std::min(i, 8));
        }
    });
}

TEST_CASE("RENDER15 point light component and object activity clear and restore native values", "[native][gl][lighting][isolated]")
{
    IsolatedGl([]
    {
        NativeRenderFixture fixture;
        render::LightingRenderModule lighting(MakeCamera(fixture));
        auto shader = fixture.Scene.Assets->GetById<render::Shader>(REI_SHADER_SIMPLE_LIT_ASSET_ID);
        const auto entity = fixture.Scene.Entity(101);
        fixture.Scene.Add(entity, 7306, false);
        fixture.Scene.Registry->Get<ActiveTag>(entity);
        auto& light = fixture.Scene.Registry->Get<render::PointLight>(entity);
        light.SetStrength(0.75f);
        light.SetRange(7.5f);
        const auto verify = [&](const i32 count)
        {
            fixture.Scene.World->Refresh();
            lighting.OnBeforeRender();
            lighting.SetLightValues(*shader.Get());
            REQUIRE(ReadPointLightCount(*shader.Get()) == count);
            if (count == 0) RequireEmptyLightSlots(*shader.Get(), 0);
            else
            {
                REQUIRE(ReadFloatUniform(*shader.Get(), "_PointLights[0].Strength") == 0.75f);
                REQUIRE(ReadFloatUniform(*shader.Get(), "_PointLights[0].Range") == light.GetRange());
            }
        };
        verify(1);
        light.SetRange(3.25f);
        verify(1);
        light.Disable();
        verify(0);
        light.Enable();
        verify(1);
        fixture.Scene.Registry->Del<ActiveTag>(entity);
        verify(0);
        fixture.Scene.Registry->Get<ActiveTag>(entity);
        verify(1);
    });
}

TEST_CASE("RENDER16 ambient selects first enabled active source and clears previous selection", "[native][gl][lighting][isolated]")
{
    IsolatedGl([]
    {
        NativeRenderFixture fixture;
        render::LightingRenderModule lighting(MakeCamera(fixture));
        auto shader = fixture.Scene.Assets->GetById<render::Shader>(REI_SHADER_SIMPLE_LIT_ASSET_ID);
        const auto first = fixture.Scene.Entity(101);
        const auto second = fixture.Scene.Entity(102);
        fixture.Scene.Add(first, 7307, false);
        fixture.Scene.Add(second, 7307, false);
        fixture.Scene.Registry->Get<ActiveTag>(first);
        fixture.Scene.Registry->Get<ActiveTag>(second);
        auto& firstLight = fixture.Scene.Registry->Get<render::AmbientLight>(first);
        auto& secondLight = fixture.Scene.Registry->Get<render::AmbientLight>(second);
        firstLight.REI_SET(SerializedField("_strength", 0.75f));
        secondLight.REI_SET(SerializedField("_strength", 0.25f));
        const auto verify = [&](const f32 strength)
        {
            fixture.Scene.World->Refresh();
            lighting.OnBeforeRender();
            lighting.SetLightValues(*shader.Get());
            REQUIRE(ReadFloatUniform(*shader.Get(), "_AmbientLight.Strength") == strength);
        };
        firstLight.Disable();
        verify(0.25f);
        firstLight.Enable();
        verify(0.75f);
        fixture.Scene.Registry->Del<ActiveTag>(first);
        verify(0.25f);
        secondLight.Disable();
        verify(0);
        fixture.Scene.Registry->Del<render::AmbientLight>(second);
        verify(0);
    });
}

TEST_CASE("Point light range persists with legacy default and rejects invalid distances", "[native][lighting][isolated]")
{
    Isolated([]
    {
        BehaviourFixture fixture;
        const auto entity = fixture.Entity();
        fixture.Add(entity, 7306, false);
        auto& light = fixture.Registry->Get<render::PointLight>(entity);
        CHECK(light.GetRange() == 10);
        light.REI_SET(SerializedField("_strength", 0.5f));
        CHECK(light.GetRange() == 10);
        light.SetRange(12.5f);
        const auto saved = light.REI_GET();
        CHECK(saved.at("_range") == 12.5f);
        light.SetRange(1);
        light.REI_SET(SerializedField("_range", saved.at("_range").get<f32>()));
        CHECK(light.GetRange() == 12.5f);
        for (const f32 range : {0.0f, -1.0f, std::numeric_limits<f32>::infinity(), std::numeric_limits<f32>::quiet_NaN()})
        {
            light.SetRange(range);
            CHECK(light.GetRange() == 0);
        }
        light.SetRange(0.001f);
        CHECK(light.GetRange() == 0.01f);
        light.REI_SET(SerializedField("_range", -2.0f));
        CHECK(light.GetRange() == 0);
    });
}

TEST_CASE("RENDER17 point light pixels attenuate smoothly and retain material alpha", "[native][gl][lighting][isolated]")
{
    IsolatedGl([]
    {
        NativeRenderFixture fixture;
        render::FrameBuffer target(32, 32);
        target.EnableBuffer(32, 32);
        // Float target reads linear light directly, without sRGB encoding or LDR clipping.
        glBindTexture(GL_TEXTURE_2D, target.GetColorTexture());
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA32F, 32, 32, 0, GL_RGBA, GL_FLOAT, nullptr);
        REQUIRE(glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE);
        glViewport(0, 0, 32, 32);
        glDisable(GL_BLEND);
        glDisable(GL_DEPTH_TEST);
        const auto shader = fixture.Scene.Assets->GetById<render::Shader>(REI_SHADER_SIMPLE_LIT_ASSET_ID);
        auto material = fixture.Scene.Assets->CreateAsset<render::Material>(shader);
        material->SetColor("_Color", render::Color(1, 1, 1, 0.4f));
        material->SetFloat("_Shininess", 100000);
        material->SetTexture("_MainTex", fixture.Scene.Assets->GetById<render::Texture>(REI_WHITE_FALLBACK_TEXTURE_ID));
        material->SetDepth(false);
        render::Mesh quad("point light attenuation oracle", {
            {{-1, -1, 0}, {0, 0, 1}, {0, 0}}, {{1, -1, 0}, {0, 0, 1}, {1, 0}},
            {{1, 1, 0}, {0, 0, 1}, {1, 1}}, {{-1, 1, 0}, {0, 0, 1}, {0, 1}}
        }, {0, 1, 2, 0, 2, 3});
        quad.PostLoad();
        const auto pixel = [&](const f32 distance, const f32 range)
        {
            material->Use();
            shader->SetViewMatrices(glm::ortho(-1.0f, 1.0f, -1.0f, 1.0f, 0.1f, 10.0f), glm::mat4(1), glm::translate(glm::mat4(1), glm::vec3(0, 0, -2)));
            shader->SetInt("_PointLightsCount", 1);
            shader->SetFloat("_AmbientLight.Strength", 0);
            shader->SetColor("_AmbientLight.Color", render::Color::White());
            // The center sample is at (1/32, 1/32, -2): constant incidence angle.
            shader->SetVector3("_PointLights[0].Position", {1.0f / 32, 1.0f / 32, -2 + distance});
            shader->SetFloat("_PointLights[0].Strength", 0.25f);
            shader->SetFloat("_PointLights[0].Range", range);
            shader->SetColor("_PointLights[0].Color", render::Color(1, 1, 1, 0));
            glClear(GL_COLOR_BUFFER_BIT);
            quad.Render();
            std::array<f32, 4> value{};
            glReadPixels(16, 16, 1, 1, GL_RGBA, GL_FLOAT, value.data());
            for (const auto channel : value) REQUIRE(std::isfinite(channel));
            REQUIRE(value[3] == Catch::Approx(0.4f).margin(1e-6f));
            return value[0];
        };
        const f32 oneUnit = pixel(1, 1000);
        REQUIRE(oneUnit == Catch::Approx(0.25f).margin(1e-5f));
        CHECK(pixel(2, 1000) / oneUnit == Catch::Approx(0.25f).margin(1e-5f));
        CHECK(pixel(4, 1000) / oneUnit == Catch::Approx(0.0625f).margin(1e-5f));
        CHECK(pixel(2, 4) == Catch::Approx(0.054931640625f).margin(1e-5f));
        CHECK(pixel(3.99f, 4) < 1e-5f);
        CHECK(pixel(4, 4) == 0);
        CHECK(pixel(5, 4) == 0);
        CHECK(pixel(1, 0) == 0);
        CHECK(pixel(1, -1) == 0);
        CHECK(pixel(0, 4) == 0);
        CHECK(pixel(0.00001f, 4) >= 0);
        quad.Dispose();
        REQUIRE(glGetError() == GL_NO_ERROR);
    });
}

TEST_CASE("RENDER18 light source material stays visible without scene illumination", "[native][gl][lighting][isolated]")
{
    IsolatedGl([]
    {
        NativeRenderFixture fixture;
        render::FrameBuffer target(32, 32);
        target.EnableBuffer(32, 32);
        glViewport(0, 0, 32, 32);
        glDisable(GL_BLEND);
        const auto shader = fixture.Scene.Assets->GetById<render::Shader>(REI_SHADER_LIGHT_SOURCE_ASSET_ID);
        auto material = fixture.Scene.Assets->CreateAsset<render::Material>(shader);
        material->SetColor("_Color", render::Color(1, 0.5f, 0, 1));
        material->SetFloat("_Strength", 1);
        material->SetDepth(false);
        render::Mesh quad("light source material oracle", {
            {{-1, -1, 0}, {0, 0, 1}, {0, 0}}, {{1, -1, 0}, {0, 0, 1}, {1, 0}},
            {{1, 1, 0}, {0, 0, 1}, {1, 1}}, {{-1, 1, 0}, {0, 0, 1}, {0, 1}}
        }, {0, 1, 2, 0, 2, 3});
        quad.PostLoad();
        material->Use();
        shader->SetViewMatrices(glm::mat4(1), glm::mat4(1), glm::mat4(1));
        quad.Render();
        RequirePixel(ReadPixel(), {255, 128, 0, 255});
        quad.Dispose();
        REQUIRE(glGetError() == GL_NO_ERROR);
    });
}


TEST_CASE("LIGHT_SNAPSHOT01 snapshot survives repeated draws and updates parent transforms next frame", "[native][gl][lighting][uniform-batch][isolated]")
{
    IsolatedGl([]
    {
        NativeRenderFixture fixture;
        auto camera = MakeCamera(fixture);
        auto shader = fixture.Scene.Assets->GetById<render::Shader>(REI_SHADER_SIMPLE_LIT_ASSET_ID);
        const auto parent = fixture.Scene.Entity(901);
        const auto entity = fixture.Scene.Entity(902);
        fixture.Scene.Add(entity, 7306, false);
        auto& light = fixture.Scene.Registry->Get<render::PointLight>(entity);
        light.SetStrength(3);
        light.SetRange(7);
        auto& transform = fixture.Scene.Registry->Get<Transform>(entity);
        transform.SetParent(parent);
        transform.SetLocalPosition({1, 2, 3});
        fixture.Scene.Registry->Get<Transform>(parent).SetLocalPosition({4, 5, 6});
        fixture.Scene.Registry->Get<ActiveTag>(entity);
        fixture.Scene.World->Refresh();
        fixture.Scene.World->RefreshAll();
        render::LightingRenderModule module(camera);
        module.OnBeforeRender();
        module.SetLightValues(*shader.Get());
        light.SetStrength(8);
        fixture.Scene.Registry->Get<Transform>(parent).SetLocalPosition({10, 20, 30});
        module.SetLightValues(*shader.Get());
        REQUIRE(ReadFloatUniform(*shader.Get(), "_PointLights[0].Strength") == 3);
        auto readPosition = [&]
        {
            shader->Use();
            i32 program = 0;
            glGetIntegerv(GL_CURRENT_PROGRAM, &program);
            std::array<f32, 3> value{};
            glGetUniformfv(program, shader->GetLocation("_PointLights[0].Position"), value.data());
            return value;
        };
        REQUIRE(readPosition() == std::array<f32, 3>{5, 7, 9});
        module.OnBeforeRender();
        module.SetLightValues(*shader.Get());
        REQUIRE(ReadFloatUniform(*shader.Get(), "_PointLights[0].Strength") == 8);
        REQUIRE(readPosition() == std::array<f32, 3>{11, 22, 33});
        REQUIRE(glGetError() == GL_NO_ERROR);
    });
}

TEST_CASE("LIGHT_SNAPSHOT02 snapshot restores native light values after material and raw GL writes", "[native][gl][lighting][uniform-batch][isolated]")
{
    IsolatedGl([]
    {
        NativeRenderFixture fixture;
        auto camera = MakeCamera(fixture);
        auto shader = fixture.Scene.Assets->GetById<render::Shader>(REI_SHADER_SIMPLE_LIT_ASSET_ID);
        render::LightingRenderModule module(camera);
        module.OnBeforeRender();
        module.SetLightValues(*shader.Get());
        render::Material overrideMaterial(shader);
        overrideMaterial.SetFloat("_AmbientLight.Strength", 9);
        overrideMaterial.Use();
        REQUIRE(ReadBoundFloatUniform(*shader.Get(), "_AmbientLight.Strength") == 9);
        module.SetLightValues(*shader.Get());
        REQUIRE(ReadBoundFloatUniform(*shader.Get(), "_AmbientLight.Strength") == 0);

        shader->Use();
        glUniform1f(shader->GetLocation("_AmbientLight.Strength"), 7);
        REQUIRE(ReadBoundFloatUniform(*shader.Get(), "_AmbientLight.Strength") == 7);
        module.SetLightValues(*shader.Get());
        REQUIRE(ReadBoundFloatUniform(*shader.Get(), "_AmbientLight.Strength") == 0);

        glUniform1f(shader->GetLocation("_AmbientLight.Strength"), 5);
        render::Shader::InvalidateProgramBinding();
        module.SetLightValues(*shader.Get());
        REQUIRE(ReadBoundFloatUniform(*shader.Get(), "_AmbientLight.Strength") == 0);
        shader->Delete();
        shader->PostLoad();
        module.SetLightValues(*shader.Get()); // Same frame, fresh program revision.
        REQUIRE(ReadFloatUniform(*shader.Get(), "_AmbientLight.Strength") == 0);
        RequireEmptyLightSlots(*shader.Get(), 0);
        REQUIRE(glGetError() == GL_NO_ERROR);
    });
}

TEST_CASE("LIGHT_SNAPSHOT03 sun direction uses the camera orientation prepared for the frame", "[native][gl][lighting][directional-light][isolated]")
{
    IsolatedGl([]
    {
        NativeRenderFixture fixture;
        auto camera = MakeCamera(fixture);
        const auto sun = fixture.Scene.Entity(905);
        fixture.Scene.Add(sun, 7320, false);
        fixture.Scene.Registry->Get<render::DirectionalLight>(sun).SetStrength(1);
        fixture.Scene.Registry->Get<ActiveTag>(sun);
        fixture.Scene.World->Refresh();
        fixture.Scene.World->RefreshAll();

        const auto shader = fixture.Scene.Assets->GetById<render::Shader>(REI_SHADER_SIMPLE_LIT_ASSET_ID);
        render::LightingRenderModule module(camera);
        const auto requireDirection = [&](const glm::vec3& expected)
        {
            module.SetLightValues(*shader.Get());
            const render::Shader::UniformBatch uniforms(*shader.Get());
            const auto location = shader->GetLocation("_DirectionalLightDirection");
            REQUIRE(location >= 0);
            i32 program = 0;
            glGetIntegerv(GL_CURRENT_PROGRAM, &program);
            std::array<f32, 3> value{};
            glGetUniformfv(program, location, value.data());
            CHECK(glm::distance(glm::vec3(value[0], value[1], value[2]), expected) < 0.00001f);
            CHECK(ReadBoundFloatUniform(*shader.Get(), "_DirectionalLightStrength") == 1);
            REQUIRE(glGetError() == GL_NO_ERROR);
        };

        module.OnBeforeRender();
        requireDirection({0, 0, -1});
        module.OnAfterRender();

        auto& cameraTransform = camera->GetCamera().Get().GetTransform();
        cameraTransform.SetLocalPosition({10, 2, -4});
        camera->OnBeforeRender();
        module.OnBeforeRender();
        requireDirection({0, 0, -1});

        cameraTransform.SetRotation(math::Vector3(0, 90, 0));
        camera->OnBeforeRender();
        requireDirection({0, 0, -1});
        module.OnAfterRender();

        module.OnBeforeRender();
        requireDirection({1, 0, 0});
        module.OnAfterRender();
    });
}

TEST_CASE("SHADER_CONTEXT01 shader batch rebinds shared programs when GL context changes", "[native][gl][lighting][uniform-batch][isolated]")
{
    IsolatedGl([]
    {
        NativeRenderFixture fixture;
        auto shader = fixture.Scene.Assets->GetById<render::Shader>(REI_SHADER_SIMPLE_LIT_ASSET_ID);
        render::Shader::UniformBatch batch(*shader.Get());
        shader->SetFloat("_Shininess", 3);
        i32 program = 0;
        glGetIntegerv(GL_CURRENT_PROGRAM, &program);
        REQUIRE(program != 0);
        auto* second = glfwCreateWindow(32, 32, "shared uniform test", nullptr, fixture.Gl.Window());
        REQUIRE(second != nullptr);
        const auto other = std::unique_ptr<GLFWwindow, decltype(&glfwDestroyWindow)>(second, glfwDestroyWindow);
        glfwMakeContextCurrent(second);
        i32 currentProgram = -1;
        glGetIntegerv(GL_CURRENT_PROGRAM, &currentProgram);
        REQUIRE(currentProgram == 0);
        {
            const render::Shader::UniformBatch secondContextBatch(*shader.Get());
            glGetIntegerv(GL_CURRENT_PROGRAM, &currentProgram);
            REQUIRE(currentProgram == program);
        }

        glfwMakeContextCurrent(fixture.Gl.Window());
        shader->SetFloat("_Shininess", 3);
        glfwMakeContextCurrent(second);
        glUseProgram(0);
        shader->SetFloat("_Shininess", 3);
        REQUIRE(glGetError() == GL_NO_ERROR);
        glUniform1f(shader->GetLocation("_Shininess"), 9);
        shader->SetFloat("_Shininess", 3);
        REQUIRE(ReadFloatUniform(*shader.Get(), "_Shininess") == 3);
        shader->SetFloat("_Shininess", 8);
        glfwMakeContextCurrent(fixture.Gl.Window());
        shader->SetFloat("_Shininess", 3);
        REQUIRE(ReadFloatUniform(*shader.Get(), "_Shininess") == 3);
        REQUIRE(glGetError() == GL_NO_ERROR);
    });
}

TEST_CASE("Lighting Only preserves light color and cutout coverage while neutralizing the material", "[native][gl][lighting-only][isolated]")
{
    IsolatedGl([]
    {
        NativeRenderFixture fixture;
        auto camera = MakeCamera(fixture);
        const auto ambientEntity = fixture.Scene.Entity(101);
        fixture.Scene.Add(ambientEntity, 7307, false);
        fixture.Scene.Registry->Get<ActiveTag>(ambientEntity);
        auto& ambient = fixture.Scene.Registry->Get<render::AmbientLight>(ambientEntity);
        fixture.Scene.World->Refresh();
        render::LightingRenderModule lighting(camera);
        render::FrameModelMatrices matrices;
        render::GeometryRenderModule geometry(*camera, lighting, matrices);

        const auto shader = fixture.Scene.Assets->GetById<render::Shader>(REI_SHADER_SIMPLE_LIT_CUTOUT_ASSET_ID);
        const auto texture = fixture.Scene.Assets->CreateAsset<render::Texture>(1, 1, GL_RGBA, std::vector<u8>{255, 0, 0, 128});
        render::Material material(shader);
        material.SetTexture("_MainTex", texture);
        material.SetFloat("_AlphaCutoff", 0.25f);
        render::Model model("cutout quad", render::Mesh("quad", {
            {{-0.5f, -0.5f, 0}, {0, 0, 1}, {0, 0}}, {{0.5f, -0.5f, 0}, {0, 0, 1}, {1, 0}},
            {{0.5f, 0.5f, 0}, {0, 0, 1}, {1, 1}}, {{-0.5f, 0.5f, 0}, {0, 0, 1}, {0, 1}}
        }, {0, 1, 2, 0, 2, 3}));
        model.PostLoad();

        const auto at = [&](const i32 entityId, const f32 x)
        {
            auto matrix = glm::mat4(1);
            matrix[3] = glm::vec4(x, 0, 4, 1);
            return render::FrameMesh{fixture.Scene.Entity(entityId), model, material, matrix};
        };
        const std::array meshes{at(102, 0), at(103, -1.5f), at(104, 1.5f)};
        render::FrameBuffer target(32, 32, render::FrameBufferFormat::LinearHdr);
        target.EnableBuffer(32, 32);
        glViewport(0, 0, 32, 32);

        const auto draw = [&](const bool lightingOnly, const std::span<const render::FrameMesh> visible)
        {
            lighting.OnBeforeRender();
            glClearColor(0, 0, 0, 1);
            glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
            geometry.RenderScene(visible, 0, SORTING_ORDER_POST_PROCESSING - 1, lightingOnly);
            lighting.OnAfterRender();
            return ReadPixel();
        };
        RequirePixel(draw(false, meshes), {255, 0, 0, 255});
        RequirePixel(draw(true, meshes), {128, 128, 128, 255});
        const auto& variant = shader->GetLightingOnlyVariant();
        CHECK(&variant != shader.Get());
        CHECK(variant.GetMeshInstancedVariant() != nullptr);
        RequirePixel(draw(true, std::span(meshes).first(1)), {128, 128, 128, 255});

        ambient.REI_SET(SerializedField("_strength", 0.5f));
        RequirePixel(draw(true, meshes), {64, 64, 64, 255});
        material.SetFloat("_AlphaCutoff", 0.75f);
        RequirePixel(draw(true, meshes), {0, 0, 0, 255});
        material.SetFloat("_AlphaCutoff", 0.25f);
        RequirePixel(draw(false, meshes), {128, 0, 0, 255});

        ambient.REI_SET(SerializedField("_color", {{"r", {{"Value", 0.0f}}}, {"g", {{"Value", 0.0f}}},
            {"b", {{"Value", 1.0f}}}, {"a", {{"Value", 1.0f}}}}));
        RequirePixel(draw(true, meshes), {0, 0, 64, 255});
        CHECK(glGetError() == GL_NO_ERROR);
    });
}

TEST_CASE("Lighting Only output preserves RGB light without blending in the back buffer", "[native][gl][lighting-only][isolated]")
{
    IsolatedGl([]
    {
        NativeRenderFixture fixture;
        auto camera = MakeCamera(fixture);
        render::PostProcessingModule module(camera);
        module.Setup();
        render::FrameBuffer source(32, 32, render::FrameBufferFormat::LinearHdr);
        glClearColor(1, 0, 0, 0.5f);
        glClear(GL_COLOR_BUFFER_BIT);
        render::FrameBuffer target(32, 32);
        glClearColor(0, 0, 1, 1);
        glClear(GL_COLOR_BUFFER_BIT);
        glDisable(GL_DEPTH_TEST);
        glEnable(GL_BLEND);
        glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);

        render::RendererSettings settings;
        settings.SetFxaaEnabled(false);
        settings.SetToneMapping(render::Off);
        const auto draw = [&](const RenderMode mode)
        {
            camera->GetCamera().Get().SetRenderMode(mode);
            module.OnBeforeRender(settings);
            module.Render(source);
            module.OnAfterRender();
            return ReadPixel();
        };
        RequirePixel(draw(LightingOnly), {255, 0, 0, 255});
        glDisable(GL_BLEND);
        RequirePixel(draw(Shaded), {255, 0, 0, 128});
    });
}

TEST_CASE("RENDER09 overlay postprocessing preserves flat input color", "[native][coverage][coverage-remaining][gl][postprocessing][isolated]")
{
    IsolatedGl([]
    {
        NativeRenderFixture fixture;
        auto camera = MakeCamera(fixture);
        render::PostProcessingModule module(camera);
        module.Setup();
        render::FrameBuffer source(32, 32);
        glClearColor(0.25f, 0.5f, 0.75f, 1);
        glClear(GL_COLOR_BUFFER_BIT);
        render::FrameBuffer target(32, 32);
        glDisable(GL_DEPTH_TEST);
        module.OnBeforeRender();
        module.Render(source);
        RequirePixel(ReadPixel(), {137, 188, 225, 255});
    });
}

TEST_CASE("CAPTURE01 frame capture accepts one pending callback and rejects empty or busy", "[native][coverage][coverage-remaining][gl][capture][isolated]")
{
    IsolatedGl([]
    {
        NativeRenderFixture fixture;
        const std::vector<std::unique_ptr<render::CustomRenderModule>> custom;
        render::DefaultRenderScenario scenario(fixture.Gl.Window(), custom);
        i32 called = 0;
        REQUIRE_FALSE(scenario.RequestFrameCapture({}));
        REQUIRE(scenario.RequestFrameCapture([&](const u8*, i32, i32) { ++called; }));
        REQUIRE_FALSE(scenario.RequestFrameCapture([&](const u8*, i32, i32) { ++called; }));
        scenario.Dispose();
        REQUIRE(called == 1);
    });
}

TEST_CASE("CAPTURE02 no-camera frame callback reads current dimensions and black pixels once", "[native][coverage][coverage-remaining][gl][capture][isolated]")
{
    IsolatedGl([]
    {
        NativeRenderFixture fixture;
        const std::vector<std::unique_ptr<render::CustomRenderModule>> custom;
        render::DefaultRenderScenario scenario(fixture.Gl.Window(), custom);
        i32 called = 0, width = 0, height = 0;
        i32 expectedWidth = 0, expectedHeight = 0;
        glfwGetFramebufferSize(fixture.Gl.Window(), &expectedWidth, &expectedHeight);
        std::vector<u8> image;
        REQUIRE(scenario.RequestFrameCapture([&](const u8* pixels, const i32 w, const i32 h)
        {
            ++called; width = w; height = h;
            if (pixels) image.assign(pixels, pixels + w * h * 4);
        }));
        glBindFramebuffer(GL_FRAMEBUFFER, 0);
        scenario.RenderWithoutCamera();
        scenario.RenderWithoutCamera();
        scenario.Dispose();
        REQUIRE(called == 1);
        REQUIRE(width == expectedWidth);
        REQUIRE(height == expectedHeight);
        REQUIRE(image.size() == static_cast<size_t>(expectedWidth) * expectedHeight * 4);
        for (u32 i = 0; i < image.size(); i += 4)
        {
            REQUIRE(image[i] == 0);
            REQUIRE(image[i + 1] == 0);
            REQUIRE(image[i + 2] == 0);
            REQUIRE(image[i + 3] == 255);
        }
    });
}

TEST_CASE("CAPTURE03 Dispose cancels pending capture exactly once and closes admission", "[native][coverage][coverage-remaining][gl][capture][isolated]")
{
    IsolatedGl([]
    {
        NativeRenderFixture fixture;
        const std::vector<std::unique_ptr<render::CustomRenderModule>> custom;
        render::DefaultRenderScenario scenario(fixture.Gl.Window(), custom);
        i32 called = 0;
        REQUIRE(scenario.RequestFrameCapture([&](const u8* pixels, const i32 w, const i32 h)
        {
            ++called;
            CHECK(pixels == nullptr); CHECK(w == 0); CHECK(h == 0);
        }));
        scenario.Dispose();
        scenario.Dispose();
        REQUIRE(called == 1);
        REQUIRE_FALSE(scenario.RequestFrameCapture([](const u8*, i32, i32) {}));
    });
}

TEST_CASE("CAPTURE04 concurrent requests admit exactly one native callback", "[native][coverage][coverage-remaining][gl][capture][isolated]")
{
    IsolatedGl([]
    {
        NativeRenderFixture fixture;
        const std::vector<std::unique_ptr<render::CustomRenderModule>> custom;
        render::DefaultRenderScenario scenario(fixture.Gl.Window(), custom);
        std::atomic<i32> accepted = 0, called = 0;
        std::vector<std::thread> threads;
        for (i32 i = 0; i < 8; ++i) threads.emplace_back([&]
        {
            if (scenario.RequestFrameCapture([&](const u8*, i32, i32) { ++called; })) ++accepted;
        });
        for (auto& thread : threads) thread.join();
        REQUIRE(accepted == 1);
        scenario.Dispose();
        REQUIRE(called == 1);
    });
}

TEST_CASE("CAPTURE05 no-camera capture follows resized hidden window dimensions", "[native][coverage][coverage-remaining][gl][capture][isolated]")
{
    IsolatedGl([]
    {
        NativeRenderFixture fixture;
        const std::vector<std::unique_ptr<render::CustomRenderModule>> custom;
        render::DefaultRenderScenario scenario(fixture.Gl.Window(), custom);
        glfwSetWindowSize(fixture.Gl.Window(), 19, 13);
        glfwPollEvents();
        i32 expectedWidth = 0, expectedHeight = 0;
        glfwGetFramebufferSize(fixture.Gl.Window(), &expectedWidth, &expectedHeight);
        i32 width = 0, height = 0;
        REQUIRE(scenario.RequestFrameCapture([&](const u8*, const i32 w, const i32 h) { width = w; height = h; }));
        glBindFramebuffer(GL_FRAMEBUFFER, 0);
        scenario.RenderWithoutCamera();
        scenario.Dispose();
        REQUIRE(width == expectedWidth);
        REQUIRE(height == expectedHeight);
    });
}

TEST_CASE("CAPTURE06 camera capture can queue a second capture for the next frame", "[native][gl][capture][isolated]")
{
    IsolatedGl([]
    {
        NativeRenderFixture fixture;
        const std::vector<std::unique_ptr<render::CustomRenderModule>> custom;
        render::DefaultRenderScenario scenario(fixture.Gl.Window(), custom);
        render::BaseRenderScenario& frame = scenario;
        auto camera = MakeCamera(fixture);
        camera->GetCamera().Get().SetRenderMode(WireframeLines);
        frame.Setup();
        frame.SetCamera(camera->GetCamera());

        i32 called = 0, width = 0, height = 0;
        i32 nextCaptureCalls = 0;
        bool nextCaptureAccepted = false;
        i32 expectedWidth = 0, expectedHeight = 0;
        glfwGetFramebufferSize(fixture.Gl.Window(), &expectedWidth, &expectedHeight);
        REQUIRE(frame.RequestFrameCapture([&](const u8* pixels, const i32 w, const i32 h)
        {
            if (!pixels) return;
            ++called;
            width = w;
            height = h;
            nextCaptureAccepted = frame.RequestFrameCapture([&](const u8* nextPixels, i32, i32)
            {
                if (nextPixels) ++nextCaptureCalls;
            });
        }));

        frame.OnBeforeRender(render::RendererSettings::Fallback());
        frame.Render();
        CHECK(called == 0);
        frame.OnAfterRender();
        CHECK(width == expectedWidth);
        CHECK(height == expectedHeight);
        CHECK(called == 1);
        REQUIRE(nextCaptureAccepted);
        CHECK(nextCaptureCalls == 0);

        frame.OnBeforeRender(render::RendererSettings::Fallback());
        frame.Render();
        frame.OnAfterRender();
        CHECK(called == 1);
        CHECK(nextCaptureCalls == 1);
        frame.Dispose();
    });
}

namespace
{
    struct GpuQuerySpy
    {
        inline static PFNGLGETQUERYOBJECTIVPROC OriginalAvailable = nullptr;
        inline static PFNGLGETQUERYOBJECTUI64VPROC OriginalResult = nullptr;
        inline static bool ForceUnavailable = true;
        inline static u32 ResultReads = 0;

        GpuQuerySpy()
        {
            OriginalAvailable = glad_glGetQueryObjectiv;
            OriginalResult = glad_glGetQueryObjectui64v;
            ForceUnavailable = true;
            ResultReads = 0;
            glad_glGetQueryObjectiv = +[](GLuint query, GLenum name, GLint* value)
            {
                if (ForceUnavailable) { *value = 0; return; }
                OriginalAvailable(query, name, value);
            };
            glad_glGetQueryObjectui64v = +[](GLuint query, GLenum name, GLuint64* value)
            {
                ++ResultReads;
                OriginalResult(query, name, value);
            };
        }

        ~GpuQuerySpy()
        {
            glad_glGetQueryObjectiv = OriginalAvailable;
            glad_glGetQueryObjectui64v = OriginalResult;
        }
    };
}

TEST_CASE("GPU01 asynchronous timer never blocks on unavailable results or crosses captures", "[native][gl][gpu-profiling][render-profiling][isolated]")
{
    IsolatedGl([]
    {
        NativeGlFixture gl;
        REQUIRE(glQueryCounter != nullptr);
        REQUIRE(glGetQueryObjectui64v != nullptr);
        const auto previous = std::getenv("REI_PROFILE_GPU");
        const std::string previousValue = previous ? previous : "";
        REQUIRE(_putenv_s("REI_PROFILE_GPU", "1") == 0);
        profiling::GpuTimer timer(profiling::markers::GPU_SCENE_NS.Id, profiling::markers::GPU_SCENE_SAMPLES.Id);
        REQUIRE(_putenv_s("REI_PROFILE_GPU", previousValue.c_str()) == 0);
        GpuQuerySpy spy;
        profiling::ProfilingService profiler;
        REQUIRE(profiler.Register(profiling::markers::ALL));
        REQUIRE(std::string(profiler.RequestCapture(1).Status) == "queued");
        profiler.BeginFrame();
        {
            REI_PROFILE_SCOPE(profiling::markers::SCENE.Id, timer);

            glClear(GL_COLOR_BUFFER_BIT);
        }
        glFlush();
        timer.Poll();
        REQUIRE(GpuQuerySpy::ResultReads == 0);
        profiler.EndFrame();
        profiler.BeginFrame();
        profiler.EndFrame();
        REQUIRE(std::string(profiler.RequestCapture(1).Status) == "queued");
        profiler.BeginFrame();
        GpuQuerySpy::ForceUnavailable = false;
        auto awaitReads = [&](u32 count)
        {
            const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(2);
            while (GpuQuerySpy::ResultReads < count && std::chrono::steady_clock::now() < deadline)
            {
                timer.Poll();
                std::this_thread::sleep_for(std::chrono::milliseconds(1));
            }
            REQUIRE(GpuQuerySpy::ResultReads == count);
        };
        awaitReads(2); // Old capture completes; its GPU result must be discarded.
        {
            REI_PROFILE_SCOPE(profiling::markers::SCENE.Id, timer);

            glClear(GL_COLOR_BUFFER_BIT);
        }
        glFlush();
        awaitReads(4);
        profiler.EndFrame();
        profiler.BeginFrame();
        const auto snapshot = profiler.CopySnapshot(profiling::SnapshotView::LastCapture);
        const auto metric = [&](u64 id) -> const profiling::Metric&
        {
            for (u32 i = 0; i < snapshot.MetricCount; ++i)
                if (snapshot.Metrics[i].Id == id) return snapshot.Metrics[i];
            throw std::runtime_error("Render metric missing");
        };
        REQUIRE(metric(profiling::markers::GPU_SCENE_SAMPLES.Id).Value == 1);
        REQUIRE(metric(profiling::markers::GPU_SCENE_NS.Id).Value > 0);
        REQUIRE(metric(profiling::markers::SCENE.Id).Calls == 1);
        REQUIRE(snapshot.InvalidFrames == 0);
        REQUIRE(glGetError() == GL_NO_ERROR);
        profiler.Shutdown();
    });
}

TEST_CASE("BOUNDS01 sphere overlap preserves edges and transformed model extents", "[native][bounds][lighting-culling]")
{
    math::Bounds bounds;
    REQUIRE(bounds.IntersectsSphere({100, 100, 100}, 1)); // Unknown geometry cannot reject.
    bounds.Include({-1, -2, -3});
    bounds.Include({1, 2, 3});
    REQUIRE(bounds.IntersectsSphere({2, 0, 0}, 1)); // Tangent sphere.
    REQUIRE_FALSE(bounds.IntersectsSphere({2.01f, 0, 0}, 1));
    REQUIRE_FALSE(bounds.IntersectsSphere({0, 0, 0}, 0));
    REQUIRE_FALSE(bounds.IntersectsSphere({0, 0, 0}, -1));
    glm::mat4 matrix(1);
    matrix[0] = glm::vec4(0, -2, 0, 0); // Rotation with negative/nonuniform scale.
    matrix[1] = glm::vec4(3, 1, 0, 0); // Parent shear.
    matrix[2] = glm::vec4(0, 0, 0.5f, 0);
    matrix[3] = glm::vec4(10, 20, 30, 1);
    const auto transformed = bounds.Transform(matrix);
    REQUIRE(transformed.IsValid());
    for (u32 corner = 0; corner < 8; ++corner)
    {
        const glm::vec3 point((corner & 1) ? 1 : -1, (corner & 2) ? 2 : -2, (corner & 4) ? 3 : -3);
        const auto world = glm::vec3(matrix * glm::vec4(point, 1));
        REQUIRE(transformed.IntersectsSphere(world, 0.001f));
    }
    REQUIRE(transformed.IntersectsSphere({17, 20, 30}, 1));
    REQUIRE_FALSE(transformed.IntersectsSphere({17.1f, 20, 30}, 1));
    matrix[0][3] = 1;
    REQUIRE_FALSE(bounds.Transform(matrix).IsValid());
    bounds.Include({std::numeric_limits<f32>::quiet_NaN(), 0, 0});
    REQUIRE_FALSE(bounds.IsValid());
    REQUIRE(bounds.IntersectsSphere({100, 100, 100}, 1));
}

TEST_CASE("BOUNDS02 cached model bounds include vertices across every mesh without BVH faces", "[native][gl][bounds][lighting-culling][isolated]")
{
    IsolatedGl([]
    {
        NativeRenderFixture fixture;
        std::vector<render::Mesh> meshes;
        meshes.emplace_back("left", std::vector<render::Vertex>{{{-8, -1, 0}, {}, {}}, {{-4, 1, 0}, {}, {}}}, std::vector<u32>{});
        meshes.emplace_back("right", std::vector<render::Vertex>{{{4, -2, 1}, {}, {}}, {{9, 2, 1}, {}, {}}}, std::vector<u32>{});
        render::Model model("multi mesh", meshes);
        REQUIRE(model.GetBounds().IsValid());
        REQUIRE(model.GetBounds().Min == glm::vec3(-8, -2, 0));
        REQUIRE(model.GetBounds().Max == glm::vec3(9, 2, 1));
        REQUIRE(model.GetBounds().Transform(glm::mat4(1)).IntersectsSphere({9.5f, 0, 0}, 1));
        REQUIRE(glGetError() == GL_NO_ERROR);
    });
}

TEST_CASE("LIGHT_CULL01 per-object selection reaches later lights and clears shared shader slots", "[native][gl][lighting][lighting-culling][isolated]")
{
    IsolatedGl([]
    {
        NativeRenderFixture fixture;
        render::RendererSettings projectSettings;
        projectSettings.SetMaxPointLights(8);
        auto camera = MakeCamera(fixture);
        auto shader = fixture.Scene.Assets->GetById<render::Shader>(REI_SHADER_SIMPLE_LIT_ASSET_ID);
        std::vector<ecs::Entity> entities;
        entities.reserve(6);
        for (i32 i = 0; i < 6; ++i)
        {
            entities.push_back(fixture.Scene.Entity(1200 + i));
            fixture.Scene.Add(entities[i], 7306, false);
            auto& light = fixture.Scene.Registry->Get<render::PointLight>(entities[i]);
            light.SetStrength(static_cast<f32>(i + 1));
            light.SetRange(1);
            fixture.Scene.Registry->Get<Transform>(entities[i]).SetLocalPosition(i < 4 ? math::Vector3(100 + static_cast<f32>(i), 0, 0) : math::Vector3(i == 4 ? 0 : 2, 0, 0));
            fixture.Scene.Registry->Get<ActiveTag>(entities[i]);
        }
        const auto spot = fixture.Scene.Entity(1210);
        fixture.Scene.Add(spot, 7311, false);
        fixture.Scene.Registry->Get<render::SpotLight>(spot).SetStrength(9);
        fixture.Scene.Registry->Get<ActiveTag>(spot);

        fixture.Scene.World->Refresh();
        fixture.Scene.World->RefreshAll();
        math::Bounds bounds;
        bounds.Include({-1, -1, -1});
        bounds.Include({1, 1, 1});
        render::LightingRenderModule module(camera);
        module.OnBeforeRender(projectSettings);
        module.SetLightValues(*shader.Get(), bounds);
        REQUIRE(ReadPointLightCount(*shader.Get()) == 2);
        REQUIRE(ReadFloatUniform(*shader.Get(), "_PointLights[0].Strength") == 5);
        REQUIRE(ReadFloatUniform(*shader.Get(), "_PointLights[1].Strength") == 6);
        REQUIRE(ReadFloatUniform(*shader.Get(), "_SpotLights[0].Strength") == 9);
        RequireEmptyLightSlots(*shader.Get(), 2);
        // Another object shares this program; its empty selection must replace the old slots.
        const auto farMatrix = glm::translate(glm::mat4(1), glm::vec3(-100, 0, 0));
        module.SetLightValues(*shader.Get(), bounds, farMatrix);
        REQUIRE(ReadPointLightCount(*shader.Get()) == 0);
        RequireEmptyLightSlots(*shader.Get(), 0);
        // Unknown geometry preserves scene order up to the camera budget.
        module.SetLightValues(*shader.Get());
        REQUIRE(ReadPointLightCount(*shader.Get()) == 6);
        REQUIRE(ReadFloatUniform(*shader.Get(), "_PointLights[0].Strength") == 1);
        // A moving source takes effect at next snapshot, never halfway through a frame.
        fixture.Scene.Registry->Get<Transform>(entities[0]).SetLocalPosition({0, 0, 0});
        module.SetLightValues(*shader.Get(), bounds);
        REQUIRE(ReadPointLightCount(*shader.Get()) == 2);
        module.OnBeforeRender(projectSettings);
        module.SetLightValues(*shader.Get(), bounds);
        REQUIRE(ReadPointLightCount(*shader.Get()) == 3);
        REQUIRE(ReadFloatUniform(*shader.Get(), "_PointLights[0].Strength") == 1);
        fixture.Scene.Registry->Get<render::PointLight>(entities[0]).SetRange(0);
        module.OnBeforeRender(projectSettings);
        module.SetLightValues(*shader.Get(), bounds);
        REQUIRE(ReadPointLightCount(*shader.Get()) == 2);
        REQUIRE(glGetError() == GL_NO_ERROR);
    });
}

TEST_CASE("LIGHT_CULL02 fixed-count custom shader still receives world positions", "[native][gl][lighting][lighting-culling][isolated]")
{
    IsolatedGl([]
    {
        NativeRenderFixture fixture;
        auto camera = MakeCamera(fixture);
        TemporaryDirectory files;
        const auto content = RenderTextBytes(R"(
#ifdef VERTEX
void main() { REI_CalculateFragPosAndNormal(); REI_CalculatePointLightPositions(); }
#endif
#ifdef FRAGMENT
void main() { FragColor = vec4(_PointLights[0].Position, 1); }
#endif
)");
        resources::BinaryReader reader(files.Write("fixed-light.bin", content).string());
        render::Shader shader(reader);
        shader.PostLoad();
        REQUIRE(shader.GetLocation("_PointLightsCount") == -1);
        const auto entity = fixture.Scene.Entity(1300);
        fixture.Scene.Add(entity, 7306, false);
        fixture.Scene.Registry->Get<Transform>(entity).SetLocalPosition({8, 9, 10});
        fixture.Scene.Registry->Get<ActiveTag>(entity);
        fixture.Scene.World->Refresh();
        fixture.Scene.World->RefreshAll();
        render::LightingRenderModule module(camera);
        module.OnBeforeRender();
        module.SetLightValues(shader);
        shader.Use();
        i32 program = 0;
        glGetIntegerv(GL_CURRENT_PROGRAM, &program);
        std::array<f32, 3> position{};
        glGetUniformfv(program, shader.GetLocation("_PointLights[0].Position"), position.data());
        REQUIRE(position == std::array<f32, 3>{8, 9, 10});
        REQUIRE(glGetError() == GL_NO_ERROR);
    });
}

TEST_CASE("A fixed-count spot shader uploads only changed values and clears removed lights", "[native][gl][lighting][lighting-culling][isolated]")
{
    IsolatedGl([]
    {
        NativeRenderFixture fixture;
        auto camera = MakeCamera(fixture);
        TemporaryDirectory files;
        const auto content = RenderTextBytes(R"(
#ifdef VERTEX
void main() { REI_CalculateFragPosAndNormal(); }
#endif
#ifdef FRAGMENT
void main() { FragColor = vec4(_SpotLights[0].Strength, 0, 0, 1); }
#endif
)");
        resources::BinaryReader reader(files.Write("fixed-spot-light.bin", content).string());
        render::Shader shader(reader);
        shader.PostLoad();
        REQUIRE(shader.GetLocation("_PointLightsCount") == -1);
        REQUIRE(shader.GetLocation("_SpotLightsCount") == -1);
        const auto entity = fixture.Scene.Entity(1301);
        fixture.Scene.Add(entity, 7311, false);
        fixture.Scene.Registry->Get<render::SpotLight>(entity).SetStrength(0.75f);
        fixture.Scene.Registry->Get<ActiveTag>(entity);
        fixture.Scene.World->Refresh();

        render::LightingRenderModule module(camera);
        module.OnBeforeRender();
        profiling::ProfilingService profiler;
        REQUIRE(profiler.Register(profiling::markers::ALL));
        const auto uploads = [&]
        {
            REQUIRE(std::string(profiler.RequestCapture(1).Status) == "queued");
            profiler.BeginFrame();
            module.SetLightValues(shader);
            profiler.EndFrame();
            profiler.BeginFrame();
            profiler.EndFrame();
            const auto capture = profiler.CopySnapshot(profiling::SnapshotView::LastCapture);
            REQUIRE(capture.State == profiling::CaptureState::Complete);
            for (u32 i = 0; i < capture.MetricCount; ++i)
                if (capture.Metrics[i].Id == profiling::markers::UNIFORMS_LIGHTING.Id) return capture.Metrics[i].Value;
            FAIL("Missing lighting uniform upload count");
            return u64{0};
        };

        CHECK(uploads() == 1);
        CHECK(uploads() == 0);
        REQUIRE(ReadBoundFloatUniform(shader, "_SpotLights[0].Strength") == 0.75f);

        fixture.Scene.Registry->Del<render::SpotLight>(entity);
        fixture.Scene.World->Refresh();
        module.OnBeforeRender();
        CHECK(uploads() == 1);
        CHECK(ReadFloatUniform(shader, "_SpotLights[0].Strength") == 0.0f);
        CHECK(glGetError() == GL_NO_ERROR);
    });
}

TEST_CASE("LIGHT_BUDGET01 project settings change budget without relinking shader and clears unused slots", "[native][gl][lighting][lighting-culling][isolated]")
{
    IsolatedGl([]
    {
        NativeRenderFixture fixture;
        auto camera = MakeCamera(fixture);
        auto shader = fixture.Scene.Assets->GetById<render::Shader>(REI_SHADER_SIMPLE_LIT_ASSET_ID);
        const auto revision = shader->GetProgramRevision();
        for (i32 i = 0; i < 9; ++i)
        {
            const auto entity = fixture.Scene.Entity(1500 + i);
            fixture.Scene.Add(entity, 7306, false);
            fixture.Scene.Registry->Get<ActiveTag>(entity);
            fixture.Scene.Registry->Get<render::PointLight>(entity).SetStrength(static_cast<f32>(i + 1));
        }
        fixture.Scene.World->Refresh();
        render::LightingRenderModule module(camera);
        const auto verify = [&](const i32 expected, const render::RendererSettings& settings = render::RendererSettings::Fallback())
        {
            module.OnBeforeRender(settings);
            module.SetLightValues(*shader.Get());
            REQUIRE(ReadPointLightCount(*shader.Get()) == expected);
            RequireEmptyLightSlots(*shader.Get(), expected);
            REQUIRE(shader->GetProgramRevision() == revision);
        };
        verify(4);
        auto settings = fixture.Scene.Assets->CreateAsset<render::RendererSettings>();
        for (const i32 limit : {3, 0, 8, 1})
        {
            settings->SetMaxPointLights(limit);
            verify(limit, *settings.Get());
        }
        auto replacement = fixture.Scene.Assets->CreateAsset<render::RendererSettings>();
        replacement->SetMaxPointLights(5);
        verify(5, *replacement.Get());
        verify(4);
        camera->SetCamera({});
        verify(4);
        REQUIRE(glGetError() == GL_NO_ERROR);
    });
}

TEST_CASE("LIGHT_CACHE01 unchanged objects skip intersections while all selection inputs stay live", "[native][gl][lighting][lighting-culling][isolated]")
{
    IsolatedGl([]
    {
        NativeRenderFixture fixture;
        render::RendererSettings projectSettings;
        projectSettings.SetMaxPointLights(8);
        auto camera = MakeCamera(fixture);
        auto shader = fixture.Scene.Assets->GetById<render::Shader>(REI_SHADER_SIMPLE_LIT_ASSET_ID);
        const auto object = fixture.Scene.Entity(1600);
        const auto objectParent = fixture.Scene.Entity(1601);
        const auto lightParent = fixture.Scene.Entity(1602);
        const auto first = fixture.Scene.Entity(1603);
        fixture.Scene.Add(first, 7306, false);
        fixture.Scene.Registry->Get<ActiveTag>(first);
        fixture.Scene.Registry->Get<Transform>(object).SetParent(objectParent);
        fixture.Scene.Registry->Get<Transform>(first).SetParent(lightParent);
        fixture.Scene.Registry->Get<render::PointLight>(first).SetRange(1);
        fixture.Scene.Registry->Get<render::PointLight>(first).SetStrength(2);
        fixture.Scene.World->Refresh();
        fixture.Scene.World->RefreshAll();
        math::Bounds bounds;
        bounds.Include({-1, -1, -1});
        bounds.Include({1, 1, 1});
        render::LightingRenderModule module(camera);
        profiling::ProfilingService profiler;
        REQUIRE(profiler.Register(profiling::markers::ALL));
        const auto verify = [&](const i32 count, const bool expectTests)
        {
            REQUIRE(std::string(profiler.RequestCapture(1).Status) == "queued");
            profiler.BeginFrame();
            module.OnBeforeRender(projectSettings);
            module.SetLightValues(*shader.Get(), bounds, fixture.Scene.Registry->Get<Transform>(object).CalculateWorldModelMatrix(), object);
            module.OnAfterRender();
            profiler.EndFrame();
            // Frame metrics publish at the next start boundary, including inter-frame work.
            profiler.BeginFrame();
            profiler.EndFrame();
            const auto snapshot = profiler.CopySnapshot(profiling::SnapshotView::LastCapture);
            REQUIRE(snapshot.State == profiling::CaptureState::Complete);
            REQUIRE(snapshot.InvalidFrames == 0);
            u64 tested = 0;
            for (u32 i = 0; i < snapshot.MetricCount; ++i)
                if (snapshot.Metrics[i].Id == profiling::markers::LIGHTING_TESTED.Id) tested = snapshot.Metrics[i].Value;
            REQUIRE((tested > 0) == expectTests);
            REQUIRE(ReadPointLightCount(*shader.Get()) == count);
            RequireEmptyLightSlots(*shader.Get(), count);
        };
        verify(1, true);
        verify(1, false);
        fixture.Scene.Registry->Get<render::PointLight>(first).SetStrength(7);
        fixture.Scene.Registry->Get<render::PointLight>(first).SetColor(render::Color::Red());
        verify(1, false);
        REQUIRE(ReadFloatUniform(*shader.Get(), "_PointLights[0].Strength") == 7);
        shader->Use();
        i32 program = 0;
        glGetIntegerv(GL_CURRENT_PROGRAM, &program);
        std::array<f32, 4> color{};
        glGetUniformfv(program, shader->GetLocation("_PointLights[0].Color"), color.data());
        REQUIRE(color == std::array<f32, 4>{1, 0, 0, 1});
        // Direct mutable references and parent movement must invalidate without setters on the child.
        fixture.Scene.Registry->Get<Transform>(objectParent).SetLocalPosition({100, 0, 0});
        verify(0, true);
        fixture.Scene.Registry->Get<Transform>(objectParent).SetLocalPosition({0, 0, 0});
        verify(1, true);
        fixture.Scene.Registry->Get<Transform>(lightParent).SetLocalPosition({100, 0, 0});
        verify(0, true);
        fixture.Scene.Registry->Get<render::PointLight>(first).SetRange(200);
        verify(1, true);
        fixture.Scene.Registry->Get<Transform>(lightParent).SetLocalPosition({0, 0, 0});
        fixture.Scene.Registry->Get<render::PointLight>(first).SetRange(1);
        verify(1, true);
        const auto second = fixture.Scene.Entity(1604);
        fixture.Scene.Add(second, 7306, false);
        fixture.Scene.Registry->Get<ActiveTag>(second);
        fixture.Scene.Registry->Get<render::PointLight>(second).SetRange(1);
        fixture.Scene.World->Refresh();
        fixture.Scene.World->RefreshAll();
        verify(2, true);
        fixture.Scene.Registry->Del<ActiveTag>(second);
        fixture.Scene.World->Refresh();
        verify(1, true);
        fixture.Scene.Registry->Get<ActiveTag>(second);
        fixture.Scene.World->Refresh();
        verify(2, true);
        fixture.Scene.Registry->Get<render::PointLight>(second).Disable();
        verify(1, true);
        fixture.Scene.Registry->Get<render::PointLight>(second).Enable();
        verify(2, true);
        fixture.Scene.Registry->Del<render::PointLight>(first);
        fixture.Scene.World->Refresh();
        verify(1, true);
        // Replacement geometry is independent of transform changes.
        bounds = {};
        bounds.Include({1000, 0, 0});
        bounds.Include({1001, 1, 1});
        verify(0, true);
        bounds = {};
        verify(1, true);
        bounds.Include({-1, -1, -1});
        bounds.Include({1, 1, 1});
        verify(1, true);
        const auto other = fixture.Scene.Entity(1605);
        module.OnBeforeRender(projectSettings);
        module.SetLightValues(*shader.Get(), bounds, fixture.Scene.Registry->Get<Transform>(object).CalculateWorldModelMatrix(), object);
        module.SetLightValues(*shader.Get(), bounds, glm::translate(glm::mat4(1), glm::vec3(1000, 0, 0)), other);
        REQUIRE(ReadPointLightCount(*shader.Get()) == 0);
        RequireEmptyLightSlots(*shader.Get(), 0);
        module.OnAfterRender();
        verify(1, false);
        projectSettings.SetMaxPointLights(0);
        verify(0, false);
        projectSettings.SetMaxPointLights(1);
        verify(1, true);
        // A cached selection must restore shared uniforms overwritten by a material/custom renderer.
        glUniform1f(shader->GetLocation("_PointLights[0].Strength"), 99);
        verify(1, false);
        REQUIRE(ReadFloatUniform(*shader.Get(), "_PointLights[0].Strength") == fixture.Scene.Registry->Get<render::PointLight>(second).GetStrength());
        fixture.Scene.Registry->Del<render::PointLight>(second);
        fixture.Scene.World->Refresh();
        verify(0, false);
        fixture.Scene.Add(second, 7306, false);
        fixture.Scene.World->Refresh();
        fixture.Scene.World->RefreshAll();
        verify(1, true);
        // An object skipped for a frame must be tested when drawn again.
        module.OnBeforeRender(projectSettings);
        module.OnAfterRender();
        verify(1, true);
        REQUIRE(glGetError() == GL_NO_ERROR);
    });
}

TEST_CASE("REF-04 Renderer owns built-in resources until Dispose", "[native][assets][gl][regression][isolated]")
{
    IsolatedGl([]
    {
        NativeRenderFixture fixture;
        render::Renderer renderer;
        renderer.SetTarget(fixture.Gl.Window());
        for (const auto id : {REI_ERROR_MATERIAL_ID, REI_LIGHT_SOURCE_MATERIAL_ID})
            REQUIRE(fixture.Scene.Assets->InspectLoadedAsset(id).at("status") == "loaded");
        REQUIRE(fixture.Scene.Assets->InspectLoadedAsset(REI_WHITE_FALLBACK_TEXTURE_ID).at("status") == "unsupported");
        renderer.Dispose();
        for (const auto id : {REI_ERROR_MATERIAL_ID, REI_LIGHT_SOURCE_MATERIAL_ID, REI_WHITE_FALLBACK_TEXTURE_ID})
            CHECK(fixture.Scene.Assets->InspectLoadedAsset(id).at("status") == "unloaded");
    });
}
