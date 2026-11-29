using System.Text.Json;
using Xunit.Abstractions;

namespace Rei.EngineIntegration.Tests;

[Collection(EngineLifecycleCollection.NAME)]
[Trait("Category", "EngineIntegration")]
[Trait("Area", "Physics")]
public sealed class PhysicsComponentLifecycleTests(ITestOutputHelper output)
{
    private const int ENTITY_ID = 2;

    [EngineFact]
    public async Task EditAndPlayChangesReachPhysicsAndStopRestoresSavedComponents()
    {
        await using var engine = new EngineIntegrationHarness();
        output.WriteLine($"Artifacts: {engine.RunDirectory}");
        await engine.PrepareProjectAsync(Environment.GetEnvironmentVariable("REI_TEST_ENGINE_FILE")!, Environment.GetEnvironmentVariable("REI_TEST_MSBUILD")!);
        var nativeState = Path.Combine(engine.ProjectDirectory, "physics-component-state.json");
        var source = await File.ReadAllTextAsync(Path.Combine(AppContext.BaseDirectory, "Fixtures", "PhysicsComponentProbe.cpp"));
        var app = Path.Combine(engine.ProjectDirectory, "Project", "Scripts", "ReiApp.cpp");
        var probe = source.Replace("__STATE__", nativeState);
        await File.WriteAllTextAsync(app, probe.Replace("__VERSION__", "1"));
        await engine.StartAsync();

        await AddAsync(engine, "BoxCollider");
        await AddAsync(engine, "PhysicsBody");
        await SetAsync(engine, "PhysicsBody", "_gravityFactor", 0);
        await SetAsync(engine, "PhysicsBody", "_mass", 2);
        await SetAsync(engine, "BoxCollider", "_size", Vector(1, 1, 2));
        await SetAsync(engine, "Transform", "_position", Vector(3, 2, 0));
        await SetAsync(engine, "Transform", "_rotation", Vector(0, 0, 0));
        await SetAsync(engine, "Transform", "_scale", Vector(1, 1, 1));
        await AssertStateAsync(engine, nativeState, 3, 2, 2, sphere: false, version: 1);

        await engine.AssertToolErrorAsync("rei_editor_delete_behaviour", BehaviourArgs("Transform"), "behaviour_required");
        await engine.AssertToolErrorAsync("rei_editor_delete_behaviour", BehaviourArgs("MissingCollider"), "behaviour_not_found");
        await AssertStateAsync(engine, nativeState, 3, 2, 2, sphere: false, version: 1);
        await DeleteAsync(engine, "BoxCollider", changed: true);
        await WaitForNativeAsync(engine, nativeState, native =>
            !native.GetProperty("hasBox").GetBoolean() && native.GetProperty("distance").GetDouble() < 0);
        await DeleteAsync(engine, "BoxCollider", changed: false);
        await engine.CallAsync("rei_editor_undo");
        await AssertStateAsync(engine, nativeState, 3, 2, 2, sphere: false, version: 1);

        await engine.CallAsync("rei_editor_save_project");
        var scenePath = Path.Combine(engine.ProjectDirectory, "Project", "Scenes", "New Scene.scene");
        var disk = await File.ReadAllBytesAsync(scenePath);
        AssertSavedComponents(disk);

        await engine.RunOperationAsync("rei_editor_start_playmode");
        await AssertStateAsync(engine, nativeState, 3, 2, 2, sphere: false, version: 1);
        await AddAsync(engine, "SphereCollider");
        await SetAsync(engine, "SphereCollider", "_radius", 0.3);
        await SetAsync(engine, "PhysicsBody", "_mass", 4);
        await SetAsync(engine, "BoxCollider", "_size", Vector(1, 1, 1.5));
        await SetAsync(engine, "Transform", "_position", Vector(4, 2, 0));
        await AssertStateAsync(engine, nativeState, 4, 1.5, 4, sphere: true, version: 1);
        await DeleteAsync(engine, "BoxCollider", changed: true);
        await WaitForNativeAsync(engine, nativeState, native => !native.GetProperty("hasBox").GetBoolean() &&
            native.GetProperty("hasSphere").GetBoolean() && Near(native.GetProperty("distance").GetDouble(), 3.7));
        await DeleteAsync(engine, "SphereCollider", changed: true);
        await DeleteAsync(engine, "PhysicsBody", changed: true);
        await WaitForNativeAsync(engine, nativeState, native => !native.GetProperty("hasSphere").GetBoolean() &&
            !native.GetProperty("hasBody").GetBoolean() && native.GetProperty("distance").GetDouble() < 0);
        Assert.Equal(disk, await File.ReadAllBytesAsync(scenePath));

        await engine.RunOperationAsync("rei_editor_stop_playmode");
        await AssertStateAsync(engine, nativeState, 3, 2, 2, sphere: false, version: 1);
        await File.WriteAllTextAsync(app, probe.Replace("__VERSION__", "2"));
        await engine.RunOperationAsync("rei_editor_refresh_assets");
        await AssertStateAsync(engine, nativeState, 3, 2, 2, sphere: false, version: 2);
        AssertSavedComponents(await File.ReadAllBytesAsync(scenePath));
    }

    private static Dictionary<string, object?> Vector(double x, double y, double z) => new()
    {
        ["x"] = x, ["y"] = y, ["z"] = z
    };

    private static Task<JsonElement> AddAsync(EngineIntegrationHarness engine, string behaviour) =>
        engine.CallAsync("rei_editor_add_behaviour", BehaviourArgs(behaviour));

    private static Dictionary<string, object?> BehaviourArgs(string behaviour) =>
        new() { ["entityId"] = ENTITY_ID, ["behaviourName"] = behaviour };

    private static async Task DeleteAsync(EngineIntegrationHarness engine, string behaviour, bool changed)
    {
        var result = await engine.CallAsync("rei_editor_delete_behaviour", BehaviourArgs(behaviour));
        Assert.Equal(changed, result.GetProperty("changed").GetBoolean());
        Assert.DoesNotContain(result.GetProperty("entity").GetProperty("behaviours").EnumerateArray(),
            item => item.GetProperty("name").GetString() == behaviour);
    }

    private static Task<JsonElement> SetAsync(EngineIntegrationHarness engine, string behaviour, string property, object value) =>
        engine.CallAsync("rei_editor_set_behaviour_property", new()
        {
            ["entityId"] = ENTITY_ID, ["behaviourName"] = behaviour, ["propertyName"] = property, ["value"] = value
        });

    private static JsonElement Property(JsonElement behaviour, string name) => behaviour.GetProperty("properties").EnumerateArray()
        .Single(p => p.GetProperty("name").GetString() == name).GetProperty("value");

    private static bool Near(double actual, double expected) => Math.Abs(actual - expected) < 0.0001;

    private static async Task AssertStateAsync(EngineIntegrationHarness engine, string nativeState, double x, double depth, double mass,
        bool sphere, int version)
    {
        await WaitForNativeAsync(engine, nativeState, native => native.GetProperty("probeVersion").GetInt32() == version &&
            native.GetProperty("hasBox").GetBoolean() && native.GetProperty("hasBody").GetBoolean() &&
            native.GetProperty("hasSphere").GetBoolean() == sphere && native.GetProperty("dynamic").GetBoolean() &&
            Near(native.GetProperty("x").GetDouble(), x) && Near(native.GetProperty("boxDepth").GetDouble(), depth) &&
            Near(native.GetProperty("mass").GetDouble(), mass) && Near(native.GetProperty("distance").GetDouble(), 4 - depth / 2));

        var entity = await engine.CallAsync("rei_editor_get_entity", new() { ["entityId"] = ENTITY_ID });
        var behaviours = entity.GetProperty("behaviours").EnumerateArray().ToDictionary(b => b.GetProperty("name").GetString()!);
        Assert.Equal(sphere, behaviours.ContainsKey("SphereCollider"));
        Assert.True(Near(Property(behaviours["PhysicsBody"], "_mass").GetDouble(), mass));
        Assert.True(Near(Property(behaviours["BoxCollider"], "_size").GetProperty("z").GetDouble(), depth));
        Assert.True(Near(Property(behaviours["Transform"], "_position").GetProperty("x").GetDouble(), x));
    }

    private static Task WaitForNativeAsync(EngineIntegrationHarness engine, string nativeState, Func<JsonElement, bool> matches) =>
        engine.WaitUntilAsync(async () =>
        {
            try
            {
                using var doc = JsonDocument.Parse(await File.ReadAllTextAsync(nativeState));
                return matches(doc.RootElement);
            }
            catch (IOException) { return false; }
            catch (JsonException) { return false; }
        });

    private static void AssertSavedComponents(byte[] disk)
    {
        using var doc = JsonDocument.Parse(disk);
        var entity = doc.RootElement.GetProperty("Entities").EnumerateArray().Single(e => e.GetProperty("Id").GetInt32() == ENTITY_ID);
        var data = entity.GetProperty("Behaviours").EnumerateArray().Select(b => b.GetProperty("SerializedData")).ToArray();
        var transform = data.Single(v => v.TryGetProperty("_position", out _));
        var box = data.Single(v => v.TryGetProperty("_size", out _));
        var body = data.Single(v => v.TryGetProperty("_mass", out _));
        Assert.True(Near(transform.GetProperty("_position").GetProperty("Value").GetProperty("x").GetProperty("Value").GetDouble(), 3));
        Assert.True(Near(box.GetProperty("_size").GetProperty("Value").GetProperty("z").GetProperty("Value").GetDouble(), 2));
        Assert.True(Near(body.GetProperty("_mass").GetProperty("Value").GetDouble(), 2));
        Assert.DoesNotContain(data, v => v.TryGetProperty("_radius", out _));
    }
}
