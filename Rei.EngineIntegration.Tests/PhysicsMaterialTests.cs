using System.Text.Json;
using System.Text.Json.Nodes;
using Xunit.Abstractions;
using static Rei.EngineIntegration.Tests.AssetAssertions;

namespace Rei.EngineIntegration.Tests;

[Collection(EngineLifecycleCollection.NAME)]
[Trait("Category", "EngineIntegration")]
[Trait("Area", "Physics")]
public sealed class PhysicsMaterialTests(ITestOutputHelper output)
{
    private const string DEFAULT_ID = "REI_DEFAULT_PHYSICS_MATERIAL";

    [EngineFact]
    public async Task CollidersShareMaterialValuesAndRestoreDefaultAfterProjectReopen()
    {
        await using var engine = new EngineIntegrationHarness();
        output.WriteLine($"Artifacts: {engine.RunDirectory}");
        await engine.PrepareProjectAsync(Environment.GetEnvironmentVariable("REI_TEST_ENGINE_FILE")!, Environment.GetEnvironmentVariable("REI_TEST_MSBUILD")!);
        var nativeState = Path.Combine(engine.ProjectDirectory, "physics-material-state.json");
        var source = await File.ReadAllTextAsync(Path.Combine(AppContext.BaseDirectory, "Fixtures", "PhysicsMaterialProbe.cpp"));
        await File.WriteAllTextAsync(Path.Combine(engine.ProjectDirectory, "Project", "Scripts", "ReiApp.cpp"), source.Replace("__STATE__", nativeState));
        await engine.StartAsync();

        var assetPath = Path.Combine(engine.ProjectDirectory, "Project", "Settings", "Physics", "Default Physics Material.asset");
        var scenePath = Path.Combine(engine.ProjectDirectory, "Project", "Scenes", "New Scene.scene");
        Assert.True(File.Exists(assetPath));
        foreach (var id in new[] { 1, 2 })
        {
            await engine.CallAsync("rei_editor_add_behaviour", new() { ["entityId"] = id, ["behaviourName"] = "BoxCollider" });
            await AssertColliderAsync(engine, nativeState, id, DEFAULT_ID, 0.2, 0);
        }

        await SetAsync(engine, "_friction", 0.75, DEFAULT_ID);
        await SetAsync(engine, "_bounciness", 0.45, DEFAULT_ID);
        await AssertPropertyAsync(engine, "_friction", 0.75, DEFAULT_ID);
        await AssertPropertyAsync(engine, "_bounciness", 0.45, DEFAULT_ID);
        await AssertColliderAsync(engine, nativeState, 1, DEFAULT_ID, 0.75, 0.45);
        await AssertColliderAsync(engine, nativeState, 2, DEFAULT_ID, 0.75, 0.45);

        // Package the alternate material before assigning it.
        var alternate = await engine.CallAsync("rei_editor_create_data_asset", new()
        {
            ["typeName"] = "PhysicsMaterial", ["projectPath"] = "Alternate Physics Material.asset"
        });
        var alternateId = alternate.GetProperty("asset").GetProperty("assetId").GetString()!;
        Assert.Equal("unloaded", (await engine.ReadAssetAsync(alternateId, "runtime")).GetProperty("status").GetString());
        await SetAsync(engine, "_friction", 0.35, alternateId);
        await engine.CallAsync("rei_editor_save_project");
        await engine.RestartAsync();
        await AssertColliderAsync(engine, nativeState, 1, DEFAULT_ID, 0.75, 0.45);
        await SetColliderMaterialAsync(engine, 2, alternateId);
        await AssertColliderAsync(engine, nativeState, 2, alternateId, 0.35, 0);

        await engine.CallAsync("rei_editor_set_entity_selection", new() { ["entityIds"] = new[] { 2 } });
        await SetColliderMaterialAsync(engine, 2, "");
        await AssertColliderAsync(engine, nativeState, 2, DEFAULT_ID, 0.75, 0.45);
        await engine.CallAsync("rei_editor_save_project");
        var savedScene = JsonNode.Parse(await File.ReadAllTextAsync(scenePath))!;
        foreach (var id in new[] { 1, 2 })
            Assert.Equal(DEFAULT_ID, SavedCollider(savedScene, id)["_material"]!["Value"]!["Id"]!["Value"]!.GetValue<string>());

        await engine.RestartAsync(async _ =>
        {
            // Simulate a scene from a build before the Material property was introduced.
            Assert.True(SavedCollider(savedScene, 2).Remove("_material"));
            await File.WriteAllTextAsync(scenePath, savedScene.ToJsonString());
            File.Delete(assetPath);
            File.Delete(assetPath + ".meta");
            File.Delete(nativeState);
        });
        using var meta = JsonDocument.Parse(await File.ReadAllTextAsync(assetPath + ".meta"));
        Assert.Equal(DEFAULT_ID, meta.RootElement.GetProperty("AssetId").GetString());
        await AssertColliderAsync(engine, nativeState, 1, DEFAULT_ID, 0.2, 0);
        await AssertColliderAsync(engine, nativeState, 2, DEFAULT_ID, 0.2, 0);
    }

    private static Task<JsonElement> SetColliderMaterialAsync(EngineIntegrationHarness engine, int id, string materialId) =>
        engine.CallAsync("rei_editor_set_behaviour_property", new()
        {
            ["entityId"] = id, ["behaviourName"] = "BoxCollider", ["propertyName"] = "_material",
            ["value"] = new Dictionary<string, object?> { ["Id"] = materialId }
        });

    private static JsonObject SavedCollider(JsonNode scene, int id) => scene["Entities"]!.AsArray()
        .Single(entity => entity!["Id"]!.GetValue<int>() == id)!["Behaviours"]!.AsArray()
        .Select(behaviour => behaviour!["SerializedData"]!.AsObject()).Single(properties => properties.ContainsKey("_center") && properties.ContainsKey("_size"));

    private static async Task AssertColliderAsync(EngineIntegrationHarness engine, string nativeState, int id, string materialId, double friction, double bounciness)
    {
        await engine.WaitUntilAsync(async () =>
        {
            var editor = await engine.CallAsync("rei_editor_get_entity", new() { ["entityId"] = id });
            var material = editor.GetProperty("behaviours").EnumerateArray().Single(b => b.GetProperty("name").GetString() == "BoxCollider")
                .GetProperty("properties").EnumerateArray().Single(p => p.GetProperty("name").GetString() == "_material");
            if (material.GetProperty("value").GetProperty("Id").GetString() != materialId) return false;
            try
            {
                using var native = JsonDocument.Parse(await File.ReadAllTextAsync(nativeState));
                return native.RootElement.TryGetProperty(id.ToString(), out var value) && value.GetProperty("id").GetString() == materialId
                    && Math.Abs(value.GetProperty("friction").GetDouble() - friction) < 0.00001
                    && Math.Abs(value.GetProperty("bounciness").GetDouble() - bounciness) < 0.00001;
            }
            catch (IOException) { return false; }
            catch (JsonException) { return false; }
        });
    }
}
