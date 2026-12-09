using System.Text.Json;
using System.Text.Json.Nodes;
using Xunit.Abstractions;
using static Rei.EngineIntegration.Tests.AssetAssertions;

namespace Rei.EngineIntegration.Tests;

[Collection(EngineLifecycleCollection.NAME)]
[Trait("Category", "EngineIntegration")]
[Trait("Area", "HDR")]
[Trait("Suite", "Lifecycle")]
public sealed class RendererSettingsTests(ITestOutputHelper output)
{
    private const string PROFILE_ID = "REI_DEFAULT_RENDERER_SETTINGS";
    private const string PROBE_ID = "e10c6503-f6d9-4e80-a341-bfca9313ee03";

    [EngineFact]
    public async Task ProjectSettingsAreLoadedWithoutCameraReferencesAndSurvivePlayStopAndRestart()
    {
        await using var engine = new EngineIntegrationHarness(useDebugEditorBuild: false);
        output.WriteLine($"Artifacts: {engine.RunDirectory}");
        await engine.StartAsync();
        await AssertPropertyAsync(engine, "_exposure", 0, PROFILE_ID);
        await AssertPropertyAsync(engine, "_ambientOcclusion", false, PROFILE_ID);
        await AssertPropertyAsync(engine, "_fxaa", true, PROFILE_ID);
        await AssertPropertyAsync(engine, "_msaaSamples", 4, PROFILE_ID);
        await AssertPropertyAsync(engine, "_directionalShadowDistance", 50, PROFILE_ID);
        await AssertPropertyAsync(engine, "_directionalShadowResolution", 2048, PROFILE_ID);
        await AssertPropertyAsync(engine, "_directionalShadowCascades", 4, PROFILE_ID);
        await AssertPropertyAsync(engine, "_shadowDistanceFadePercent", 5, PROFILE_ID);
        await AssertPropertyAsync(engine, "_cascadeSplits4", new[] { 12.3, 29.26, 53.6 }, PROFILE_ID);
        await AssertCameraHasNoProfileAsync(engine, 1);
        await engine.CallAsync("rei_editor_add_behaviour", new() { ["entityId"] = 2, ["behaviourName"] = "Camera" });
        await AssertCameraHasNoProfileAsync(engine, 2);

        await SetAsync(engine, "_exposure", -0.75, PROFILE_ID);
        await SetAsync(engine, "_maxPointLights", 6, PROFILE_ID);
        await SetAsync(engine, "_directionalShadowCascades", 3, PROFILE_ID);
        await SetAsync(engine, "_fxaa", false, PROFILE_ID);
        await SetAsync(engine, "_msaaSamples", 0, PROFILE_ID);
        await SetAsync(engine, "_ambientOcclusion", true, PROFILE_ID);
        await AssertPropertyAsync(engine, "_ambientOcclusion", true, PROFILE_ID);
        await AssertPropertyAsync(engine, "_exposure", -0.75, PROFILE_ID);
        await AssertPropertyAsync(engine, "_maxPointLights", 6, PROFILE_ID);
        await AssertPropertyAsync(engine, "_directionalShadowCascades", 3, PROFILE_ID);
        await AssertPropertyAsync(engine, "_fxaa", false, PROFILE_ID);

        await engine.RunOperationAsync("rei_editor_start_playmode");
        await AssertRendererAsync(engine, -0.75, 6);
        await AssertPropertyAsync(engine, "_ambientOcclusion", true, PROFILE_ID);
        await AssertPropertyAsync(engine, "_msaaSamples", 0, PROFILE_ID);
        var path = Path.Combine(engine.ProjectDirectory, "Project", "Settings", "Rendering", "Renderer Settings.asset");
        using (var saved = JsonDocument.Parse(await File.ReadAllTextAsync(path)))
        {
            var fields = saved.RootElement.GetProperty("SerializedData");
            Assert.Equal(-0.75, fields.GetProperty("_exposure").GetProperty("Value").GetDouble());
            Assert.Equal(3, fields.GetProperty("_directionalShadowCascades").GetProperty("Value").GetInt32());
            Assert.False(fields.GetProperty("_fxaa").GetProperty("Value").GetBoolean());
            Assert.True(fields.GetProperty("_ambientOcclusion").GetProperty("Value").GetBoolean());
            Assert.Equal(0, fields.GetProperty("_msaaSamples").GetProperty("Value").GetInt32());
        }

        await SetAsync(engine, "_exposure", 2, PROFILE_ID);
        await SetAsync(engine, "_fxaa", true, PROFILE_ID);
        await SetAsync(engine, "_msaaSamples", 2, PROFILE_ID);
        await SetAsync(engine, "_ambientOcclusion", false, PROFILE_ID);
        await AssertPropertyAsync(engine, "_ambientOcclusion", false, PROFILE_ID);
        await AssertRendererAsync(engine, 2, 6);
        await AssertPropertyAsync(engine, "_fxaa", true, PROFILE_ID);
        await AssertPropertyAsync(engine, "_msaaSamples", 2, PROFILE_ID);
        await engine.RunOperationAsync("rei_editor_stop_playmode");
        await WaitForProfileAsync(engine);
        await AssertPropertyAsync(engine, "_exposure", -0.75, PROFILE_ID);
        await AssertPropertyAsync(engine, "_fxaa", false, PROFILE_ID);
        await AssertPropertyAsync(engine, "_msaaSamples", 0, PROFILE_ID);
        await AssertPropertyAsync(engine, "_ambientOcclusion", true, PROFILE_ID);

        await engine.RestartAsync();
        await WaitForProfileAsync(engine);
        await AssertPropertyAsync(engine, "_exposure", -0.75, PROFILE_ID);
        await AssertPropertyAsync(engine, "_directionalShadowCascades", 3, PROFILE_ID);
        await AssertPropertyAsync(engine, "_fxaa", false, PROFILE_ID);
        await AssertPropertyAsync(engine, "_msaaSamples", 0, PROFILE_ID);
        await AssertPropertyAsync(engine, "_ambientOcclusion", true, PROFILE_ID);

        await engine.RestartAsync(async _ =>
        {
            var legacy = JsonNode.Parse(await File.ReadAllTextAsync(path))!;
            Assert.True(legacy["SerializedData"]!.AsObject().Remove("_fxaa"));
            Assert.True(legacy["SerializedData"]!.AsObject().Remove("_msaaSamples"));
            Assert.True(legacy["SerializedData"]!.AsObject().Remove("_ambientOcclusion"));
            await File.WriteAllTextAsync(path, legacy.ToJsonString());
        });
        await WaitForProfileAsync(engine);
        await AssertPropertyAsync(engine, "_fxaa", true, PROFILE_ID);
        await AssertPropertyAsync(engine, "_msaaSamples", 4, PROFILE_ID);
        await AssertPropertyAsync(engine, "_ambientOcclusion", false, PROFILE_ID);
    }

    [EngineFact]
    public async Task ProjectSettingsAreRecreatedAfterDeletion()
    {
        await using var engine = new EngineIntegrationHarness();
        output.WriteLine($"Artifacts: {engine.RunDirectory}");
        await engine.StartAsync();
        var path = Path.Combine(engine.ProjectDirectory, "Project", "Settings", "Rendering", "Renderer Settings.asset");
        Assert.True(File.Exists(path));
        await SetAsync(engine, "_exposure", 1, PROFILE_ID);
        await engine.CallAsync("rei_editor_save_project");
        await engine.RestartAsync(_ =>
        {
            File.Delete(path);
            File.Delete(path + ".meta");
            return Task.CompletedTask;
        });
        await WaitForProfileAsync(engine);
        using var meta = JsonDocument.Parse(await File.ReadAllTextAsync(path + ".meta"));
        Assert.Equal(PROFILE_ID, meta.RootElement.GetProperty("AssetId").GetString());
        await AssertPropertyAsync(engine, "_exposure", 0, PROFILE_ID);
        await engine.RunOperationAsync("rei_editor_start_playmode");
        await AssertRendererAsync(engine, 0, 4);
        await engine.RunOperationAsync("rei_editor_stop_playmode");
    }

    private static async Task AssertCameraHasNoProfileAsync(EngineIntegrationHarness engine, int id)
    {
        var entity = await engine.CallAsync("rei_editor_get_entity", new() { ["entityId"] = id });
        var properties = entity.GetProperty("behaviours").EnumerateArray().Single(item => item.GetProperty("name").GetString() == "Camera")
            .GetProperty("properties").EnumerateArray();
        Assert.DoesNotContain(properties, property => property.GetProperty("name").GetString() == "_rendererSettings");
    }

    private static Task WaitForProfileAsync(EngineIntegrationHarness engine) =>
        engine.WaitUntilAsync(async () => (await engine.ReadAssetAsync(PROFILE_ID, "runtime")).GetProperty("status").GetString() == "loaded");

    private static Task AssertRendererAsync(EngineIntegrationHarness engine, double exposure, int maxPointLights) =>
        engine.WaitUntilAsync(async () =>
        {
            var native = await engine.ReadAssetAsync(PROBE_ID, "runtime");
            if (native.GetProperty("status").GetString() != "loaded") return false;
            var values = native.GetProperty("values");
            return values.GetProperty("Samples").GetInt32() > 0 && values.GetProperty("ProfileId").GetString() == PROFILE_ID
                && Math.Abs(values.GetProperty("ExposureEV").GetDouble() - exposure) <= 0.00001
                && values.GetProperty("MaxPointLights").GetInt32() == maxPointLights;
        });
}
