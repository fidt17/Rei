#include "pch.h"
#include "catch_amalgamated.hpp"
#include "support/NativeRenderPipelineFixture.h"
#include "Api/AssetApi.h"

using namespace rei;
using namespace rei::tests;

namespace
{
    using Clock = std::chrono::steady_clock;
    using Rgba = std::array<u8, 4>;

    struct AssetEdit
    {
        std::string Id;
        const char* Type;
        std::string Before;
        std::string After;

        bool Confirm(const std::string& value) const { return SetAssetData(Id.c_str(), Type, value.c_str()); }
        bool Preview(const std::string& value) const { return QueueAssetDataPreview(Id.c_str(), value.c_str()); }
    };

    u8 DisplayCode(const f32 linear)
    {
        return static_cast<u8>(std::lround((1.055f * std::pow(linear, 1.0f / 2.4f) - 0.055f) * 255));
    }

    Rgba CenterPixel(NativeEngineFixture& engine)
    {
        const auto frame = Capture(engine);
        return Pixel(*frame, frame->Width / 2, frame->Height / 2);
    }

    bool Matches(const Rgba& actual, const Rgba& expected)
    {
        return std::ranges::equal(actual, expected, [](const u8 left, const u8 right)
        {
            return std::abs(static_cast<i32>(left) - static_cast<i32>(right)) <= 1;
        });
    }

    f64 Measure(NativeEngineFixture& engine, const AssetEdit& edit, const Rgba& expected, const bool useQueue)
    {
        const auto start = Clock::now();
        std::future<bool> legacyWrite;
        if (useQueue)
        {
            REQUIRE(edit.Preview(edit.After));
        }
        else
        {
            legacyWrite = std::async(std::launch::async, [&edit, start]
            {
                std::this_thread::sleep_until(start + std::chrono::milliseconds(40)); // Legacy inspector debounce.
                return edit.Confirm(edit.After);
            });
        }

        bool visible = false;
        do { visible = Matches(CenterPixel(engine), expected); }
        while (!visible && Clock::now() - start < std::chrono::seconds(2));
        const auto latency = std::chrono::duration<f64, std::milli>(Clock::now() - start).count();
        if (legacyWrite.valid()) REQUIRE(legacyWrite.get());
        REQUIRE(visible);
        return latency;
    }

    void CompareLatency(NativeEngineFixture& engine, const char* name, const AssetEdit& edit, const Rgba& baseline, const Rgba& expected)
    {
        std::array<f64, 9> legacy{};
        std::array<f64, 9> queued{};
        for (size_t i = 0; i < legacy.size(); ++i)
        {
            const bool queueFirst = i % 2 == 0;
            for (const bool useQueue : {queueFirst, !queueFirst})
            {
                REQUIRE(edit.Confirm(edit.Before));
                RequirePixel(CenterPixel(engine), baseline);
                (useQueue ? queued : legacy)[i] = Measure(engine, edit, expected, useQueue);
            }
        }

        std::ranges::sort(legacy);
        std::ranges::sort(queued);
        const auto report = std::format("{}, {}, {:.3f}, {:.3f}, {:.3f}, {:.3f}\n", name, legacy.size(),
            legacy[legacy.size() / 2], queued[queued.size() / 2], legacy.back(), queued.back());
        std::wstring runDirectory(32768, L'\0');
        const auto length = GetEnvironmentVariableW(L"REI_NATIVE_TEST_RUN_DIR", runDirectory.data(), static_cast<DWORD>(runDirectory.size()));
        if (length > 0 && length < runDirectory.size())
        {
            runDirectory.resize(length);
            const auto path = std::filesystem::path(runDirectory) / "asset-preview-latency.csv";
            const bool firstRow = !std::filesystem::exists(path);
            std::ofstream file(path, std::ios::app);
            if (firstRow) file << "property,samples,legacy_median_ms,queue_median_ms,legacy_max_ms,queue_max_ms\n";
            file << report;
            REQUIRE(file.good());
        }
    }
}

TEST_CASE("Asset preview coalesces color and exposure and compares frame latency", "[native][gl][engine-integration][renderer][assets][isolated]")
{
    Isolated([]
    {
        NativeEngineFixture engine(internal::engine::EditorMode, "asset-preview", PrepareRenderResources, true);
        engine.Start();
        assets::AssetRef<render::RendererSettings> settings;
        assets::AssetRef<render::Material> material;
        std::string white;
        std::string green;
        engine.OnEngineThread([&]
        {
            GetEditorEventsRelay().GridRenderSettingsReceivedEvent(render::GridRenderSettings{false, false, false, 0});
            CreateCamera();
            settings = GetAssetManager().CreateAsset<render::RendererSettings>();
            GetEngine().SetProjectRendererSettings(settings);
            const auto mesh = CreateMesh(1, render::Color::White());
            material = GetAssetManager().CreateAsset<render::Material>(GetAssetManager().GetById<render::Shader>(REI_SHADER_LIGHT_SOURCE_ASSET_ID));
            material->SetColor("_Color", render::Color::White());
            material->SetFloat("_Strength", 8);
            GetInternalWorld()->GetRegistry()->Get<render::MeshRenderer>(mesh).SetSharedMaterial(material);
            white = material->REI_GET().dump();
            auto json = material->REI_GET();
            json["Properties"]["_Color"] = {{"r", 0}, {"g", 1}, {"b", 0}, {"a", 1}};
            green = json.dump();
            Refresh();
        });

        const AssetEdit exposure{settings.Id, "DataAsset", R"({"_exposure":{"Value":0}})", R"({"_exposure":{"Value":-2}})"};
        const AssetEdit tint{material.Id, "Material", white, green};
        const auto normal = DisplayCode(8.0f / 9);
        const auto dim = DisplayCode(2.0f / 3);
        const Rgba baseline{normal, normal, normal, 255};
        RequirePixel(CenterPixel(engine), baseline);
        engine.OnEngineThread([&]
        {
            REQUIRE(exposure.Preview(R"({"_exposure":{"Value":4}})"));
            REQUIRE(tint.Preview(tint.Before));
            REQUIRE(exposure.Preview(exposure.After));
            REQUIRE(tint.Preview(tint.After));
            REQUIRE(QueueAssetDataPreview("unloaded-preview", "{}"));
            CHECK(settings->GetExposure() == 0);
        });
        RequirePixel(CenterPixel(engine), {0, dim, 0, 255});
        engine.OnEngineThread([&]
        {
            CHECK(settings->GetExposure() == -2);
            const auto color = material->REI_GET().at("Properties").at("_Color");
            CHECK(color.at("g") == 1);
            CHECK(color.at("r") == 0);
            CHECK(GetAssetManager().InspectLoadedAsset("unloaded-preview").at("status") == "unloaded");
        });

        REQUIRE(tint.Confirm(tint.Before));
        CompareLatency(engine, "Exposure", exposure, baseline, {dim, dim, dim, 255});
        REQUIRE(exposure.Confirm(exposure.Before));
        CompareLatency(engine, "MaterialColor", tint, baseline, {0, normal, 0, 255});

        REQUIRE(tint.Preview(tint.After));
        REQUIRE(exposure.Preview(exposure.After));
        REQUIRE(tint.Confirm(tint.Before));
        REQUIRE(exposure.Confirm(exposure.Before));
        RequirePixel(CenterPixel(engine), baseline);
        RequirePixel(CenterPixel(engine), baseline);
        engine.Stop();
    }, 30000, 1024);
}
