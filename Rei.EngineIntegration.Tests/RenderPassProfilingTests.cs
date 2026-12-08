using System.Text.Json;
using Xunit.Abstractions;
using static Rei.EngineIntegration.Tests.AssetAssertions;

namespace Rei.EngineIntegration.Tests;

[Collection(EngineLifecycleCollection.NAME)]
[Trait("Category", "EngineIntegration")]
[Trait("Suite", "Lifecycle")]
[Trait("Area", "Profiling")]
public sealed class RenderPassProfilingTests(ITestOutputHelper output)
{
    private const int FRAME_COUNT = 40;
    private const string SETTINGS_ID = "REI_DEFAULT_RENDERER_SETTINGS";

    [EngineFact]
    public async Task ProfileSeparatesSceneGeometryAndActiveShadowCascades()
    {
        await using var engine = new EngineIntegrationHarness();
        output.WriteLine($"Artifacts: {engine.RunDirectory}");
        await engine.StartAsync();

        await engine.CallAsync("rei_editor_add_behaviour", new() { ["entityId"] = 2, ["behaviourName"] = "MeshRenderer" });
        await engine.CallAsync("rei_editor_set_behaviour_property", new()
        {
            ["entityId"] = 2, ["behaviourName"] = "MeshRenderer", ["propertyName"] = "_model",
            ["value"] = new Dictionary<string, object?> { ["Id"] = "rei_cube.obj" },
        });
        foreach (var light in new[] { "DirectionalLight", "SpotLight" })
        {
            await engine.CallAsync("rei_editor_add_behaviour", new() { ["entityId"] = 2, ["behaviourName"] = light });
            await engine.CallAsync("rei_editor_set_behaviour_property", new()
            {
                ["entityId"] = 2, ["behaviourName"] = light, ["propertyName"] = "_castShadows", ["value"] = true,
            });
        }
        await SetCascadeCount(engine, 2);
        await engine.RunOperationAsync("rei_editor_start_playmode");

        var twoCascades = await Capture(engine);
        AssertPasses(twoCascades, 2);
        Assert.Equal(FRAME_COUNT, Metric(twoCascades, "Rei.Render.ModelMatrix").GetProperty("calls").GetInt32());
        Assert.Equal(0, Metric(twoCascades, "Rei.Render.Shadows.Directional.Cascade3").GetProperty("calls").GetInt32());
        Assert.Equal(0, Metric(twoCascades, "Rei.Gpu.Shadows.Directional.Cascade3.Samples").GetProperty("value").GetInt32());

        await SetCascadeCount(engine, 4);
        await engine.WaitUntilAsync(async () =>
        {
            var settings = await engine.ReadAssetAsync(SETTINGS_ID, "runtime");
            return settings.GetProperty("status").GetString() == "loaded" &&
                settings.GetProperty("values").GetProperty("_directionalShadowCascades").GetInt32() == 4;
        });

        var fourCascades = await Capture(engine);
        AssertPasses(fourCascades, 4);
        Assert.Equal(FRAME_COUNT, Metric(fourCascades, "Rei.Render.ModelMatrix").GetProperty("calls").GetInt32());
        Assert.Equal(
            Metric(twoCascades, "Rei.Draw.Calls").GetProperty("value").GetUInt64() + 2 * (ulong)FRAME_COUNT,
            Metric(fourCascades, "Rei.Draw.Calls").GetProperty("value").GetUInt64());
    }

    [EngineFact]
    public async Task FrameRateLimitControlsCadenceInEditorAndPlay()
    {
        await using var engine = new EngineIntegrationHarness(useDebugEditorBuild: false);
        output.WriteLine($"Artifacts: {engine.RunDirectory}");
        await engine.StartAsync();

        await AssertPropertyAsync(engine, "_frameRateLimit", 60, SETTINGS_ID);
        await Capture(engine); // Warm up the initial render before measuring cadence.
        var defaultRate = await CaptureFps(engine, "EditorMode");
        Assert.InRange(defaultRate, 50, 60.5);

        await SetAsync(engine, "_frameRateLimit", 30, SETTINGS_ID);
        await AssertPropertyAsync(engine, "_frameRateLimit", 30, SETTINGS_ID);
        var editorRate = await CaptureFps(engine, "EditorMode");
        Assert.InRange(editorRate, 25, 30.3);

        await SetAsync(engine, "_frameRateLimit", 120, SETTINGS_ID);
        await AssertPropertyAsync(engine, "_frameRateLimit", 120, SETTINGS_ID);
        var highRate = await CaptureFps(engine, "EditorMode");

        await SetAsync(engine, "_frameRateLimit", 0, SETTINGS_ID);
        await AssertPropertyAsync(engine, "_frameRateLimit", 0, SETTINGS_ID);
        var unlimitedRate = await CaptureFps(engine, "EditorMode");
        Assert.True(unlimitedRate > editorRate * 1.25);
        Assert.InRange(highRate, Math.Min(90, unlimitedRate * 0.8), 121);

        await SetAsync(engine, "_frameRateLimit", 30, SETTINGS_ID);
        await engine.RunOperationAsync("rei_editor_start_playmode");
        await AssertPropertyAsync(engine, "_frameRateLimit", 30, SETTINGS_ID);
        var playRate = await CaptureFps(engine, "PlayMode");
        Assert.InRange(playRate, 25, 30.3);

        await SetAsync(engine, "_frameRateLimit", 0, SETTINGS_ID);
        await AssertPropertyAsync(engine, "_frameRateLimit", 0, SETTINGS_ID);
        Assert.True(await CaptureFps(engine, "PlayMode") > playRate * 1.25);

        await engine.RunOperationAsync("rei_editor_stop_playmode");
        await engine.WaitUntilAsync(async () =>
            (await engine.ReadAssetAsync(SETTINGS_ID, "runtime")).GetProperty("status").GetString() == "loaded");
        await AssertPropertyAsync(engine, "_frameRateLimit", 30, SETTINGS_ID);
        var settingsPath = Path.Combine(engine.ProjectDirectory, "Project", "Settings", "Rendering", "Renderer Settings.asset");
        using var saved = JsonDocument.Parse(await File.ReadAllTextAsync(settingsPath));
        Assert.Equal(30, saved.RootElement.GetProperty("SerializedData").GetProperty("_frameRateLimit").GetProperty("Value").GetInt32());
    }

    private async Task<double> CaptureFps(EngineIntegrationHarness engine, string mode)
    {
        var profile = await Capture(engine);
        Assert.Equal(mode, profile.GetProperty("engineMode").GetString());
        var rate = profile.GetProperty("fps").GetDouble();
        output.WriteLine($"{mode}: {rate:F2} FPS");
        return rate;
    }

    private static Task<JsonElement> SetCascadeCount(EngineIntegrationHarness engine, int count) =>
        engine.CallAsync("rei_editor_set_data_asset_property", new()
        {
            ["assetId"] = SETTINGS_ID, ["propertyName"] = "_directionalShadowCascades", ["value"] = count,
        });

    private static async Task<JsonElement> Capture(EngineIntegrationHarness engine)
    {
        var started = await engine.CallAsync("rei_editor_start_profiling_capture", new() { ["frameCount"] = FRAME_COUNT });
        Assert.Equal("queued", started.GetProperty("status").GetString());
        var captureId = started.GetProperty("captureId").GetString();
        JsonElement result = default;
        await engine.WaitUntilAsync(async () =>
        {
            result = await engine.CallAsync("rei_editor_get_profiling_snapshot", new() { ["view"] = "last_capture" });
            return result.GetProperty("captureId").GetString() == captureId && result.GetProperty("captureState").GetString() == "complete";
        });
        Assert.Equal(FRAME_COUNT, result.GetProperty("sampleFrames").GetInt32());
        Assert.True(result.GetProperty("completeData").GetBoolean());
        Assert.Equal(0, result.GetProperty("droppedScopes").GetInt32());
        return result;
    }

    private static void AssertPasses(JsonElement result, int cascades)
    {
        var passes = new[] { "Geometry", "Geometry.Overlay", "Output", "Shadows.Directional", "Shadows.Spot" }
            .Concat(Enumerable.Range(1, cascades).Select(cascade => $"Shadows.Directional.Cascade{cascade}"));
        var gpuEnabled = Environment.GetEnvironmentVariable("REI_PROFILE_GPU") == "1" &&
            Metric(result, "Rei.Gpu.Unsupported").GetProperty("value").GetUInt64() == 0;
        foreach (var pass in passes)
        {
            var cpu = Metric(result, $"Rei.Render.{pass}");
            Assert.Equal(FRAME_COUNT, cpu.GetProperty("calls").GetInt32());
            Assert.True(cpu.GetProperty("inclusiveMs").GetDouble() > 0, pass);
            if (!gpuEnabled) continue;

            var samples = Metric(result, $"Rei.Gpu.{pass}.Samples").GetProperty("value").GetInt32();
            Assert.InRange(samples, 1, FRAME_COUNT);
            Assert.True(Metric(result, $"Rei.Gpu.{pass}.Nanoseconds").GetProperty("value").GetUInt64() > 0, pass);
        }

        var directional = Metric(result, "Rei.Render.Shadows.Directional").GetProperty("inclusiveMs").GetDouble();
        var layers = Enumerable.Range(1, cascades)
            .Sum(cascade => Metric(result, $"Rei.Render.Shadows.Directional.Cascade{cascade}").GetProperty("inclusiveMs").GetDouble());
        Assert.InRange(layers, 0, directional + 0.001);
    }

    private static JsonElement Metric(JsonElement profile, string name) =>
        Assert.Single(profile.GetProperty("metrics").EnumerateArray(), metric => metric.GetProperty("name").GetString() == name);
}
