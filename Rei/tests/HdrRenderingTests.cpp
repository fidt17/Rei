#include "pch.h"
#include "catch_amalgamated.hpp"
#include "support/NativeRenderPipelineFixture.h"
#include "Modules/Render/Modules/PostProcessingModule.h"
#include "Modules/Render/Shaders/ShaderUtility.h"
#include "rei_data_assets/render/RendererSettings.h"
#include <limits>

using namespace rei;
using namespace rei::tests;

namespace
{
    u8 DisplayCode(const f32 linear)
    {
        const f32 clipped = std::clamp(linear, 0.0f, 1.0f);
        const f32 srgb = clipped <= 0.0031308f ? 12.92f * clipped : 1.055f * std::pow(clipped, 1.0f / 2.4f) - 0.055f;
        return static_cast<u8>(std::lround(srgb * 255.0f));
    }

    std::shared_ptr<render::CameraModule> MakeHdrCamera(NativeRenderFixture& fixture)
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
}

TEST_CASE("HDR01 project settings serialize and sanitize invalid runtime values", "[native][hdr]")
{
    render::RendererSettings settings;
    REQUIRE(settings.GetExposure() == 0);
    REQUIRE(settings.GetToneMapping() == render::Reinhard);
    REQUIRE(settings.GetMaxPointLights() == 4);
    // Old serialized profiles omit the new field and retain its default.
    settings.REI_SET(SerializedField("_exposure", 0.0));
    REQUIRE(settings.GetMaxPointLights() == 4);
    settings.REI_SET(SerializedField("_maxPointLights", 3));
    REQUIRE(settings.GetMaxPointLights() == 3);
    settings.REI_SET(SerializedField("_exposure", 2.5));
    settings.REI_SET(SerializedField("_toneMapping", static_cast<i32>(render::Off)));
    CHECK(settings.GetExposure() == 2.5f);
    CHECK(settings.GetToneMapping() == render::Off);
    render::RendererSettings restored;
    const auto serialized = settings.REI_GET();
    restored.REI_SET(SerializedField("_exposure", serialized.at("_exposure")));
    restored.REI_SET(SerializedField("_toneMapping", serialized.at("_toneMapping")));
    CHECK(restored.GetExposure() == 2.5f);
    CHECK(restored.GetToneMapping() == render::Off);
    restored.REI_SET(SerializedField("_maxPointLights", serialized.at("_maxPointLights")));
    CHECK(restored.GetMaxPointLights() == 3);
    for (const auto [requested, expected] : {std::pair<i32, i32>{-10, 0}, {0, 0}, {4, 4}, {8, 8}, {99, 8}})
    {
        settings.SetMaxPointLights(requested);
        CHECK(settings.GetMaxPointLights() == expected);
    }
    for (const f32 invalid : {std::numeric_limits<f32>::quiet_NaN(), std::numeric_limits<f32>::infinity(), -std::numeric_limits<f32>::infinity()})
    {
        settings.SetExposure(invalid);
        CHECK(settings.GetExposure() == 0);
    }
    settings.SetExposure(100);
    CHECK(settings.GetExposure() == 16);
    settings.SetExposure(-100);
    CHECK(settings.GetExposure() == -16);
    settings.SetToneMapping(static_cast<render::ToneMappingMode>(99));
    CHECK(settings.GetToneMapping() == render::Off);
}

TEST_CASE("HDR_EXPOSURE_ALIAS old profiles retain exposure and new field wins", "[native][hdr]")
{
    render::RendererSettings settings;
    settings.REI_SET(SerializedField("_exposureEV", -2.5));
    REQUIRE(settings.GetExposure() == -2.5f);
    auto values = SerializedField("_exposureEV", 10.0);
    values.update(SerializedField("_exposure", 1.25));
    settings.REI_SET(values);
    CHECK(settings.GetExposure() == 1.25f);
    CHECK(settings.REI_GET().contains("_exposure"));
    CHECK_FALSE(settings.REI_GET().contains("_exposureEV"));
}

TEST_CASE("HDR02 linear float framebuffer keeps highlights and alpha after resize", "[native][gl][hdr][isolated]")
{
    IsolatedGl([]
    {
        NativeRenderFixture fixture;
        render::FrameBuffer buffer(32, 32, render::FrameBufferFormat::LinearHdr);
        for (const i32 size : {32, 19})
        {
            buffer.EnableBuffer(size, size);
            glBindTexture(GL_TEXTURE_2D, buffer.GetColorTexture());
            i32 format = 0;
            glGetTexLevelParameteriv(GL_TEXTURE_2D, 0, GL_TEXTURE_INTERNAL_FORMAT, &format);
            CHECK(format == GL_RGBA16F);
            glClearColor(2, 4, 8, 0.5f);
            glClear(GL_COLOR_BUFFER_BIT);
            std::array<f32, 4> pixel{};
            glReadPixels(1, 1, 1, 1, GL_RGBA, GL_FLOAT, pixel.data());
            CHECK((pixel == std::array<f32, 4>{2, 4, 8, 0.5f}));
        }
        CHECK(glGetError() == GL_NO_ERROR);
    });
}

TEST_CASE("MSAA resolves fractional coverage into HDR and supports resize and disabling", "[native][gl][hdr][isolated]")
{
    IsolatedGl([]
    {
        NativeGlFixture gl;
        constexpr auto vertex = "#version 330 core\n"
            "const vec2 points[3] = vec2[](vec2(-1.0,-1.0), vec2(1.0,-1.0), vec2(-1.0,0.8));"
            "void main() { gl_Position = vec4(points[gl_VertexID], 0.0, 1.0); }";
        constexpr auto fragment = "#version 330 core\n"
            "out vec4 color; void main() { color = vec4(2.0, 0.0, 0.0, 1.0); }";
        const u32 program = render::ShaderUtility().CreateShaderProgram(vertex, fragment);
        REQUIRE(program != 0);
        u32 vertexArray = 0;
        glGenVertexArrays(1, &vertexArray);
        glBindVertexArray(vertexArray);
        glUseProgram(program);
        glClearColor(0, 0, 0, 1);

        render::FrameBuffer frame(32, 32, render::FrameBufferFormat::LinearHdr);
        const auto draw = [&](const i32 size, const i32 samples)
        {
            frame.EnableBuffer(size, size, samples);
            glViewport(0, 0, size, size);
            glClear(GL_COLOR_BUFFER_BIT);
            glDrawArrays(GL_TRIANGLES, 0, 3);
            frame.ResolveColor();
            i32 target = 0;
            glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &target);
            glBindFramebuffer(GL_READ_FRAMEBUFFER, target);
            std::vector<f32> pixels(size * size);
            glReadPixels(0, 0, size, size, GL_RED, GL_FLOAT, pixels.data());
            return pixels;
        };
        const auto hasPartialCoverage = [](const auto& pixels)
        {
            return std::any_of(pixels.begin(), pixels.end(), [](const f32 red) { return red > 0 && red < 2; });
        };
        CHECK_FALSE(hasPartialCoverage(draw(32, 0)));
        const auto multisampled = draw(32, 4);
        REQUIRE(frame.GetSampleCount() > 1);
        CHECK(hasPartialCoverage(multisampled));
        CHECK(multisampled.front() == 2);
        CHECK(multisampled.back() == 0);
        CHECK(hasPartialCoverage(draw(21, 4)));
        CHECK_FALSE(hasPartialCoverage(draw(21, 0)));
        CHECK(frame.GetSampleCount() == 0);
        CHECK(glGetError() == GL_NO_ERROR);
        glDeleteVertexArrays(1, &vertexArray);
        glDeleteProgram(program);
    });
}

TEST_CASE("HDR03 final pass maps HDR once preserves alpha and reads live and replaced project settings", "[native][gl][hdr][isolated]")
{
    IsolatedGl([]
    {
        NativeRenderFixture fixture;
        auto camera = MakeHdrCamera(fixture);
        auto profile = fixture.Scene.Assets->CreateAsset<render::RendererSettings>();
        auto active = profile;
        render::PostProcessingModule module(camera);
        module.Setup();
        render::FrameBuffer source(32, 32, render::FrameBufferFormat::LinearHdr);
        glClearColor(2, 4, 8, 0.5f);
        glClear(GL_COLOR_BUFFER_BIT);
        render::FrameBuffer target(32, 32);
        glViewport(0, 0, 32, 32);
        glDisable(GL_DEPTH_TEST);
        glDisable(GL_BLEND);
        const auto frame = [&]
        {
            module.OnBeforeRender(active.IsLoaded() ? *active.Get() : render::RendererSettings::Fallback());
            module.Render(source);
            module.OnAfterRender();
        };
        const auto checkExposure = [&](const f32 ev)
        {
            profile->SetExposure(ev);
            target.EnableBuffer(32, 32);
            frame();
            const auto scale = std::exp2(ev);
            RequirePixel(ReadPixel(), {DisplayCode(2 * scale / (1 + 2 * scale)), DisplayCode(4 * scale / (1 + 4 * scale)), DisplayCode(8 * scale / (1 + 8 * scale)), 128});
        };
        checkExposure(0);
        checkExposure(-2);
        checkExposure(1);
        profile->SetToneMapping(render::Off);
        profile->SetExposure(-2);
        frame();
        RequirePixel(ReadPixel(), {DisplayCode(0.5f), 255, 255, 128});
        auto replacement = fixture.Scene.Assets->CreateAsset<render::RendererSettings>();
        replacement->SetExposure(-1);
        active = replacement;
        frame();
        RequirePixel(ReadPixel(), {DisplayCode(0.5f), DisplayCode(2.0f / 3), DisplayCode(0.8f), 128});
        source.EnableBuffer(32, 32);
        glClearColor(65504, 131008, 1e9f, 0.5f);
        glClear(GL_COLOR_BUFFER_BIT);
        target.EnableBuffer(32, 32);
        frame();
        RequirePixel(ReadPixel(), {255, 255, 255, 128});
        active = {};
        frame();
        RequirePixel(ReadPixel(), {255, 255, 255, 128});
        glClearColor(0, 0, 0, 1);
        glClear(GL_COLOR_BUFFER_BIT);
        module.Render(source);
        RequirePixel(ReadPixel(), {0, 0, 0, 255});
        CHECK(glGetError() == GL_NO_ERROR);
    });
}

TEST_CASE("HDR04 real engine tone maps scene highlights and leaves UI display colors unchanged", "[native][gl][engine-integration][renderer][hdr][isolated]")
{
    Isolated([]
    {
        NativeEngineFixture engine(internal::engine::PlayMode, "hdr", PrepareRenderResources);
        engine.Start();
        assets::AssetRef<render::RendererSettings> settings;
        engine.OnEngineThread([&]
        {
            CreateCamera();
            settings = GetAssetManager().CreateAsset<render::RendererSettings>();
            GetEngine().SetProjectRendererSettings(settings);
            const auto mesh = CreateMesh(1, render::Color::White());
            auto material = GetAssetManager().CreateAsset<render::Material>(GetAssetManager().GetById<render::Shader>(REI_SHADER_LIGHT_SOURCE_ASSET_ID));
            material->SetColor("_Color", render::Color::White());
            material->SetFloat("_Strength", 8);
            GetInternalWorld()->GetRegistry()->Get<render::MeshRenderer>(mesh).SetSharedMaterial(material);
            Refresh();
        });
        auto frame = Capture(engine);
        const auto expected = DisplayCode(8.0f / 9);
        RequirePixel(Pixel(*frame, frame->Width / 2, frame->Height / 2), {expected, expected, expected, 255});
        engine.OnEngineThread([&] { settings->SetExposure(-1); });
        frame = Capture(engine);
        const auto darker = DisplayCode(0.8f);
        RequirePixel(Pixel(*frame, frame->Width / 2, frame->Height / 2), {darker, darker, darker, 255});
        engine.OnEngineThread([]
        {
            CreateImage(CreateCanvas(), render::Color(128.0f / 255, 128.0f / 255, 128.0f / 255, 1), {32, 32}, {0, 0});
            Refresh();
        });
        frame = Capture(engine);
        RequirePixel(Pixel(*frame, frame->Width / 2, frame->Height / 2), {128, 128, 128, 255});
        engine.Stop();
    }, 30000, 1024);
}
TEST_CASE("FXAA smooths a diagonal after tone mapping and preserves flat color and alpha", "[native][gl][hdr][isolated]")
{
    IsolatedGl([]
    {
        NativeRenderFixture fixture;
        auto camera = MakeHdrCamera(fixture);
        render::PostProcessingModule module(camera);
        module.Setup();
        render::RendererSettings settings;
        render::FrameBuffer source(32, 32, render::FrameBufferFormat::LinearHdr);
        render::FrameBuffer target(32, 32);
        glDisable(GL_DEPTH_TEST);
        glDisable(GL_BLEND);

        for (const i32 size : {32, 21})
        {
            camera->GetCamera().Get().SetOutputSize(size, size);
            camera->OnBeforeRender();
            glViewport(0, 0, size, size);
            source.EnableBuffer(size, size);
            glClearColor(0, 0, 0, 0.5f);
            glClear(GL_COLOR_BUFFER_BIT);
            glEnable(GL_SCISSOR_TEST);
            glClearColor(2, 2, 2, 0.5f);
            for (i32 y = 0; y < size; ++y)
            {
                glScissor(0, y, y, 1);
                glClear(GL_COLOR_BUFFER_BIT);
            }
            glDisable(GL_SCISSOR_TEST);

            const auto renderFrame = [&](const bool fxaa)
            {
                settings.SetFxaaEnabled(fxaa);
                target.EnableBuffer(size, size);
                module.OnBeforeRender(settings);
                module.Render(source);
                module.OnAfterRender();
            };
            const auto bright = DisplayCode(2.0f / 3);
            const auto edge = size / 2;
            renderFrame(false);
            RequirePixel(ReadPixel(edge, edge), {0, 0, 0, 128});
            RequirePixel(ReadPixel(edge - 1, edge), {bright, bright, bright, 128});

            renderFrame(true);
            const auto smooth = ReadPixel(edge, edge);
            CHECK(smooth[0] > 0);
            CHECK(smooth[0] < bright);
            CHECK(std::abs(static_cast<i32>(smooth[3]) - 128) <= 1);
            RequirePixel(ReadPixel(2, size - 3), {bright, bright, bright, 128});
            RequirePixel(ReadPixel(size - 3, 2), {0, 0, 0, 128});

            renderFrame(false);
            RequirePixel(ReadPixel(edge, edge), {0, 0, 0, 128});
        }
        CHECK(glGetError() == GL_NO_ERROR);
    });
}

namespace
{
    struct UniformWriteCounter
    {
        inline static UniformWriteCounter* Current = nullptr;
        PFNGLUNIFORM1FPROC FloatFunction = glad_glUniform1f;
        PFNGLUNIFORM1IPROC IntFunction = glad_glUniform1i;
        i32 FloatWrites = 0;
        i32 IntWrites = 0;

        UniformWriteCounter()
        {
            Current = this;
            glad_glUniform1f = +[](GLint location, GLfloat value)
            {
                Current->FloatWrites++;
                Current->FloatFunction(location, value);
            };
            glad_glUniform1i = +[](GLint location, GLint value)
            {
                Current->IntWrites++;
                Current->IntFunction(location, value);
            };
        }

        ~UniformWriteCounter()
        {
            glad_glUniform1f = FloatFunction;
            glad_glUniform1i = IntFunction;
            Current = nullptr;
        }
    };
}

TEST_CASE("HDR05 uniforms change only with effective settings and reset after shader recreation", "[native][gl][hdr][isolated]")
{
    IsolatedGl([]
    {
        NativeRenderFixture fixture;
        auto camera = MakeHdrCamera(fixture);
        auto profile = fixture.Scene.Assets->CreateAsset<render::RendererSettings>();
        auto active = profile;
        render::PostProcessingModule module(camera);
        module.Setup();
        render::FrameBuffer source(32, 32, render::FrameBufferFormat::LinearHdr);
        source.EnableBuffer(32, 32);
        glClearColor(2, 4, 8, 1);
        glClear(GL_COLOR_BUFFER_BIT);
        render::FrameBuffer target(32, 32);
        target.EnableBuffer(32, 32);
        glViewport(0, 0, 32, 32);
        glDisable(GL_DEPTH_TEST);
        glDisable(GL_BLEND);
        UniformWriteCounter writes;
        const auto frame = [&]
        {
            module.OnBeforeRender(active.IsLoaded() ? *active.Get() : render::RendererSettings::Fallback());
            module.Render(source);
            module.OnAfterRender();
        };
        frame();
        RequirePixel(ReadPixel(), {DisplayCode(2.0f / 3), DisplayCode(0.8f), DisplayCode(8.0f / 9), 255});
        REQUIRE(writes.FloatWrites == 1);
        REQUIRE(writes.IntWrites == 1);
        frame();
        frame();
        CHECK(writes.FloatWrites == 1);
        CHECK(writes.IntWrites == 1);
        profile->SetExposure(-1);
        frame();
        CHECK(writes.FloatWrites == 2);
        CHECK(writes.IntWrites == 1);
        profile->SetToneMapping(render::Off);
        frame();
        CHECK(writes.FloatWrites == 2);
        CHECK(writes.IntWrites == 2);
        auto same = fixture.Scene.Assets->CreateAsset<render::RendererSettings>();
        same->SetExposure(-1);
        same->SetToneMapping(render::Off);
        active = same;
        frame();
        CHECK(writes.FloatWrites == 2);
        CHECK(writes.IntWrites == 2);
        camera->GetCamera().Get().SetRenderMode(Grayscale);
        frame();
        CHECK(writes.FloatWrites == 3);
        CHECK(writes.IntWrites == 3);
        camera->GetCamera().Get().SetRenderMode(Shaded);
        frame();
        CHECK(writes.FloatWrites == 3);
        CHECK(writes.IntWrites == 3);
        const auto material = fixture.Scene.Assets->GetById<render::Material>(REI_OVERLAY_TEXTURE_MATERIAL_ID);
        auto shader = material->GetShaderAsset();
        shader->Delete();
        shader->PostLoad();
        frame();
        CHECK(writes.FloatWrites == 4);
        CHECK(writes.IntWrites == 4);
        RequirePixel(ReadPixel(), {255, 255, 255, 255});
        active = {};
        frame();
        CHECK(writes.FloatWrites == 5);
        CHECK(writes.IntWrites == 4);
        active = profile;
        profile.Record->State = assets::AssetState::Unloaded;
        frame();
        CHECK(writes.FloatWrites == 5);
        CHECK(writes.IntWrites == 4);
        profile.Record->State = assets::AssetState::Loaded;
        frame();
        CHECK(writes.FloatWrites == 6);
        CHECK(writes.IntWrites == 4);
        same->SetToneMapping(render::Reinhard);
        active = same;
        camera->GetCamera().Get().SetRenderMode(Inversion);
        frame();
        RequirePixel(ReadPixel(), {DisplayCode(0.5f), DisplayCode(1.0f / 3), DisplayCode(0.2f), 255});
        CHECK(writes.FloatWrites == 7);
        CHECK(writes.IntWrites == 5);
        frame();
        CHECK(writes.FloatWrites == 7);
        CHECK(writes.IntWrites == 5);
        camera->GetCamera().Get().SetRenderMode(Shaded);
        frame();
        RequirePixel(ReadPixel(), {DisplayCode(0.5f), DisplayCode(2.0f / 3), DisplayCode(0.8f), 255});
        CHECK(writes.FloatWrites == 7);
        CHECK(writes.IntWrites == 6);
        camera->SetCamera({});
        frame();
        CHECK(writes.FloatWrites == 7);
        CHECK(writes.IntWrites == 6);
        CHECK(glGetError() == GL_NO_ERROR);
    });
}
