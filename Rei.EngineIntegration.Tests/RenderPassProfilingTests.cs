using System.Text.Json;
using Xunit.Abstractions;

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
