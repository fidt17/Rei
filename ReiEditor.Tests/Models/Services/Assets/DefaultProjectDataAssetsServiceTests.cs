using Newtonsoft.Json.Linq;
using ReiEditor.Models.EditorApp.EditorProcedures;
using ReiEditor.Models.ProjectManagement.Active;
using ReiEditor.Models.Resources;
using ReiEditor.Models.Services.Assets;
using ReiEditor.Models.Services.Assets.Creation;
using ReiEditor.Models.Services.Assets.DataAssets;
using ReiEditor.Models.Services.Assets.Meta;
using ReiEditor.Models.Services.Assets.Scripting.Serialization;
using ReiEditor.Models.Services.Assets.Scripting.Serialization.Types;
using ReiEditor.Models.Services.Components;
using ReiEditor.Models.Services.Serialization;
using ReiEditor.Tests.Infrastructure.Fixtures;
using ReiEditor.Tests.Infrastructure.TestDoubles;

namespace ReiEditor.Tests.Models.Services.Assets;

[Trait("Category", "FileSystem")]
public sealed class DefaultProjectDataAssetsServiceTests
{
    private sealed class Context : IDisposable
    {
        public TemporaryProjectFixture Project { get; } = new();
        public AssetRegistry Registry { get; } = new(new TestLogger<AssetRegistry>());
        public AssetsService Assets { get; }
        public DefaultProjectDataAssetsService Service { get; }
        public DataAssetTypeRegistry Types { get; }
        public string Path => Project.Resources.GetProjectPath("Settings/Rendering/Renderer Settings.asset");
        public string PhysicsMaterialPath => Project.Resources.GetProjectPath("Settings/Physics/Default Physics Material.asset");
        public string PhysicsSettingsPath => Project.Resources.GetProjectPath("Settings/Physics/Physics Settings.asset");

        public Context()
        {
            var serializer = new JsonSerializer();
            var metas = new MetaFilesService(Project.Resources, serializer, new TestLogger<MetaFilesService>());
            var creator = new AssetCreator(Project.Resources, serializer, new TestLogger<AssetCreator>(), Registry, metas);
            Types = new DataAssetTypeRegistry(Project.Resources, metas, creator, new TestLogger<DataAssetTypeRegistry>(), null!);
            var objects = new SerializableObjectsRegistry(new TestLogger<SerializableObjectsRegistry>());
            objects.Replace([], [new SerializableEnum { EnumName = "ToneMappingMode", Options = new() { ["Off"] = 0, ["Reinhard"] = 1 } }]);
            var properties = new SerializedPropertiesService(objects, new TestLogger<SerializedPropertiesService>());
            var schema = new DataAssetSchemaService(Types, properties, new TestLogger<DataAssetSchemaService>());
            var active = new ActiveProjectService(new TestLogger<ActiveProjectService>());
            active.OpenProject(Project.Project);
            var migrations = new TestAssetSerializerMigrationService { OnJson = (_, json) => new(json, 0, 0, false) };
            Assets = new AssetsService(new TestLogger<AssetsService>(), Project.Resources, serializer, migrations, active, new EditorProceduresService(), Registry, [schema]);
            Service = new DefaultProjectDataAssetsService(Registry, Types, schema, Assets, creator, Project.Resources);
        }

        public Task Register() => Types.RefreshAsync([new SerializableObjectInfo("rei::render", "RendererSettings", false,
            new ObjectFile<string>("", Project.Resources.GetScriptsPath("RendererSettings.h")),
            new()
            {
                ["_exposure"] = Property(SerializedTypeEnum.Float, "f32", "0"),
                ["_toneMapping"] = Property(SerializedTypeEnum.Enum, "ToneMappingMode", "Reinhard"),
                ["_directionalShadowDistance"] = Property(SerializedTypeEnum.Float, "f32", "100.0f"),
                ["_directionalShadowResolution"] = Property(SerializedTypeEnum.Integer, "i32", "1024"),
                ["_directionalShadowCascades"] = Property(SerializedTypeEnum.Integer, "i32", "2"),
                ["_shadowDistanceFadePercent"] = Property(SerializedTypeEnum.Float, "f32", "10.0f"),
                ["_cascadeSplits4"] = new(SerializedTypeEnum.Collection, "std::vector<f32>", "f32", SerializedTypeEnum.Float, "f32", null, null, false)
            }, "RendererSettings.h"),
            new SerializableObjectInfo("rei::physics", "PhysicsMaterial", false,
                new ObjectFile<string>("", Project.Resources.GetScriptsPath("PhysicsMaterial.h")),
                new() { ["_friction"] = Property(SerializedTypeEnum.Float, "f32", "0.2f"), ["_bounciness"] = Property(SerializedTypeEnum.Float, "f32", "0.0f") }, "PhysicsMaterial.h"),
            new SerializableObjectInfo("rei::physics", "PhysicsProjectSettings", false,
                new ObjectFile<string>("", Project.Resources.GetScriptsPath("CollisionLayers.h")),
                new()
                {
                    ["_rules"] = Property(SerializedTypeEnum.String, "string", ""),
                    ["_gravityY"] = Property(SerializedTypeEnum.Float, "f32", "-9.81f"),
                    ["_stepsPerSecond"] = Property(SerializedTypeEnum.Integer, "i32", "60")
                }, "CollisionLayers.h")]);

        public void Dispose() => Project.Dispose();
    }

    [Fact]
    public async Task CurrentExposureSurvivesLoadAndSave()
    {
        using var context = new Context();
        await context.Register();
        await context.Service.EnsureRendererSettings();
        var root = JObject.Parse(await File.ReadAllTextAsync(context.Path));
        var values = (JObject)root["SerializedData"]!;
        values["_exposure"]!["Value"] = -2.5;
        await File.WriteAllTextAsync(context.Path, root.ToString());
        context.Assets.Unload(SpecialAssetIds.DEFAULT_RENDERER_SETTINGS);
        var asset = await context.Assets.Load<DataAsset>(SpecialAssetIds.DEFAULT_RENDERER_SETTINGS);
        Assert.NotNull(asset);
        Assert.False(asset.HasProperty("_exposureEV"));
        Assert.Equal(-2.5, Convert.ToDouble(asset.GetProperty("_exposure").Value));
        await context.Assets.SaveProject();
        var saved = JObject.Parse(await File.ReadAllTextAsync(context.Path))["SerializedData"]!;
        Assert.Null(saved["_exposureEV"]);
        Assert.Equal(-2.5, saved["_exposure"]!["Value"]!.Value<double>());
    }

    [Fact]
    public async Task CreatesDefaultsOnceAndPreservesEditsAndRenamedLocation()
    {
        using var context = new Context();
        await context.Register();
        await context.Service.EnsureRendererSettings();
        context.Assets.Unload(SpecialAssetIds.DEFAULT_RENDERER_SETTINGS);
        var initial = await context.Assets.Load<DataAsset>(SpecialAssetIds.DEFAULT_RENDERER_SETTINGS);
        Assert.NotNull(initial);
        Assert.Equal(0.0, Convert.ToDouble(initial.GetProperty("_exposure").Value));
        Assert.Equal(1, Convert.ToInt32(initial.GetProperty("_toneMapping").Value));
        Assert.Equal(50f, Convert.ToSingle(initial.GetProperty("_directionalShadowDistance").Value));
        Assert.Equal(2048, Convert.ToInt32(initial.GetProperty("_directionalShadowResolution").Value));
        Assert.Equal(4, Convert.ToInt32(initial.GetProperty("_directionalShadowCascades").Value));
        Assert.Equal(5f, Convert.ToSingle(initial.GetProperty("_shadowDistanceFadePercent").Value));
        var splits = Assert.IsType<List<SerializedProperty>>(initial.GetProperty("_cascadeSplits4").Value);
        Assert.Equal(new[] { 12.3f, 29.26f, 53.6f }, splits.Select(split => Convert.ToSingle(split.Value)));
        var original = await File.ReadAllTextAsync(context.Path);
        Assert.Equal(SpecialAssetIds.DEFAULT_RENDERER_SETTINGS, JObject.Parse(await File.ReadAllTextAsync(context.Path + ".meta"))["AssetId"]!.Value<string>());
        initial.GetProperty("_exposure").Value = -2.5;
        initial.GetProperty("_directionalShadowResolution").Value = 512;
        await context.Service.EnsureRendererSettings();
        Assert.Equal(-2.5, initial.GetProperty("_exposure").Value);
        Assert.Equal(512, Convert.ToInt32(initial.GetProperty("_directionalShadowResolution").Value));
        Assert.Equal(original, await File.ReadAllTextAsync(context.Path));
        var renamed = context.Project.Resources.GetProjectPath("Settings/Rendering/Renamed.asset");
        File.Move(context.Path, renamed);
        File.Move(context.Path + ".meta", renamed + ".meta");
        context.Registry.UpdateRegistryPath(context.Path, renamed);
        context.Assets.Unload(SpecialAssetIds.DEFAULT_RENDERER_SETTINGS);
        await context.Service.EnsureRendererSettings();
        Assert.False(File.Exists(context.Path));
        Assert.Single(context.Registry.GetAllAssets());
    }

    [Fact]
    public async Task MissingFileIsRecreatedWithSameIdAfterRegistryRefresh()
    {
        using var context = new Context();
        await context.Register();
        await context.Service.EnsureRendererSettings();
        File.Delete(context.Path);
        File.Delete(context.Path + ".meta");
        context.Assets.Unload(SpecialAssetIds.DEFAULT_RENDERER_SETTINGS);
        context.Registry.UnregisterByPath(context.Path);
        await context.Service.EnsureRendererSettings();
        Assert.True(File.Exists(context.Path));
        Assert.Single(context.Registry.GetAllAssets());
        Assert.NotNull(await context.Assets.Load<DataAsset>(SpecialAssetIds.DEFAULT_RENDERER_SETTINGS));
    }

    [Fact]
    public async Task OccupiedNameAndOtherProfilesArePreserved()
    {
        using var context = new Context();
        await context.Register();
        Directory.CreateDirectory(System.IO.Path.GetDirectoryName(context.Path)!);
        await File.WriteAllTextAsync(context.Path, "existing file");
        await context.Service.EnsureRendererSettings();
        Assert.Equal("existing file", await File.ReadAllTextAsync(context.Path));
        var created = await context.Assets.Load<DataAsset>(SpecialAssetIds.DEFAULT_RENDERER_SETTINGS);
        Assert.NotNull(created);
        Assert.NotEqual(context.Path, created.FullPath);
    }

    [Theory]
    [InlineData(false)]
    [InlineData(true)]
    public async Task MissingTypeOrWrongAssetDoesNotCreateReplacement(bool wrongAsset)
    {
        using var context = new Context();
        if (wrongAsset)
        {
            await context.Register();
            context.Registry.RegisterNewAssets([new AssetInfo(new AssetMeta(SpecialAssetIds.DEFAULT_RENDERER_SETTINGS), context.Path)]);
        }
        await Assert.ThrowsAsync<InvalidOperationException>(() => context.Service.EnsureRendererSettings());
        Assert.False(File.Exists(context.Path));
    }

    [Fact]
    [Trait("Area", "Physics")]
    public async Task PhysicsMaterialKeepsUserEditsAndRecreatesMissingAssetWithStableId()
    {
        using var context = new Context();
        await context.Register();
        await context.Service.EnsurePhysicsMaterial();
        const string ASSET_ID = SpecialAssetIds.DEFAULT_PHYSICS_MATERIAL;
        var material = await context.Assets.Load<DataAsset>(ASSET_ID);
        Assert.NotNull(material);
        Assert.Equal(0.2f, Convert.ToSingle(material.GetProperty("_friction").Value));
        Assert.Equal(0.0f, Convert.ToSingle(material.GetProperty("_bounciness").Value));
        Assert.Equal(ASSET_ID, JObject.Parse(await File.ReadAllTextAsync(context.PhysicsMaterialPath + ".meta"))["AssetId"]!.Value<string>());

        material.GetProperty("_friction").Value = 0.7f;
        await context.Assets.SaveProject();
        context.Assets.Unload(ASSET_ID);
        await context.Service.EnsurePhysicsMaterial();
        var loaded = await context.Assets.Load<DataAsset>(ASSET_ID);
        Assert.Equal(0.7f, Convert.ToSingle(loaded!.GetProperty("_friction").Value));

        File.Delete(context.PhysicsMaterialPath);
        File.Delete(context.PhysicsMaterialPath + ".meta");
        context.Assets.Unload(ASSET_ID);
        context.Registry.UnregisterByPath(context.PhysicsMaterialPath);
        await context.Service.EnsurePhysicsMaterial();
        var restored = await context.Assets.Load<DataAsset>(ASSET_ID);
        Assert.Equal(0.2f, Convert.ToSingle(restored!.GetProperty("_friction").Value));
        Assert.Equal(0.0f, Convert.ToSingle(restored.GetProperty("_bounciness").Value));
        Assert.Equal(ASSET_ID, JObject.Parse(await File.ReadAllTextAsync(context.PhysicsMaterialPath + ".meta"))["AssetId"]!.Value<string>());
    }

    [Theory]
    [InlineData(false)]
    [InlineData(true)]
    public async Task PhysicsSettingsUseStableIdAndPreserveSavedRulesAndSimulation(bool legacy)
    {
        using var context = new Context();
        await context.Register();
        await context.Service.EnsurePhysicsSettings();
        const string id = SpecialAssetIds.PHYSICS_SETTINGS;
        Assert.Equal(id, JObject.Parse(await File.ReadAllTextAsync(context.PhysicsSettingsPath + ".meta"))["AssetId"]!.Value<string>());
        var asset = await context.Assets.Load<DataAsset>(id);
        Assert.NotNull(asset);
        var rules = CollisionLayerRules.Read(asset.GetProperty("_rules").Value)!;
        Assert.True(rules.IsEnabled(0, 0));
        Assert.True(rules.SetName(8, "Sensors"));
        rules.SetEnabled(0, 8, false);
        asset.GetProperty("_rules").Value = rules.Write();
        if (legacy)
        {
            await context.Assets.SaveProject();
            context.Assets.Unload(id);
            var path = context.PhysicsSettingsPath;
            var legacyAsset = JObject.Parse(await File.ReadAllTextAsync(path));
            var data = (JObject)legacyAsset["SerializedData"]!;
            data.Remove("_gravityY");
            data.Remove("_stepsPerSecond");
            await File.WriteAllTextAsync(path, legacyAsset.ToString());
            await context.Service.EnsurePhysicsSettings();
            asset = (await context.Assets.Load<DataAsset>(id))!;
            Assert.False(CollisionLayerRules.Read(asset.GetProperty("_rules").Value)!.IsEnabled(8, 0));
        }
        Assert.Equal(-9.81f, Convert.ToSingle(asset.GetProperty("_gravityY").Value));
        asset.GetProperty("_gravityY").Value = -4.0f;
        asset.GetProperty("_stepsPerSecond").Value = 120;
        await context.Assets.SaveProject();
        context.Assets.Unload(id);
        await context.Service.EnsurePhysicsSettings();
        var saved = await context.Assets.Load<DataAsset>(id);
        Assert.False(CollisionLayerRules.Read(saved!.GetProperty("_rules").Value)!.IsEnabled(8, 0));
        Assert.Equal(-4.0f, Convert.ToSingle(saved.GetProperty("_gravityY").Value));
        Assert.Equal(120, Convert.ToInt32(saved.GetProperty("_stepsPerSecond").Value));
    }

    private static SerializableObjectInfo.SerializedPropertyData Property(SerializedTypeEnum type, string source, string value) => new(type, source, null, SerializedTypeEnum.Invalid, null, null, value, false);
}
