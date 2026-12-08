using System;
using System.Linq;
using System.Threading.Tasks;
using ReiEditor.Models.Resources.Client;
using ReiEditor.Models.Services.Assets.Scripting.Serialization.Types;
using ReiEditor.Models.Services.Components;
using ReiEditor.Models.Services.FileSystem;
using ReiEditor.Utils.Path;

namespace ReiEditor.Models.Services.Assets.DataAssets;

public sealed class DefaultProjectDataAssetsService : IDefaultProjectDataAssetsService
{
    private readonly IAssetRegistry _assetRegistry;
    private readonly IDataAssetTypeRegistry _types;
    private readonly IDataAssetSchemaService _schema;
    private readonly IAssetsService _assets;
    private readonly IAssetCreator _creator;
    private readonly IResourceService _resources;

    public DefaultProjectDataAssetsService(IAssetRegistry assetRegistry, IDataAssetTypeRegistry types, IDataAssetSchemaService schema, IAssetsService assets, IAssetCreator creator, IResourceService resources)
    {
        _assetRegistry = assetRegistry;
        _types = types;
        _schema = schema;
        _assets = assets;
        _creator = creator;
        _resources = resources;
    }

    public Task EnsureRendererSettings() =>
        EnsureCreated("RendererSettings", SpecialAssetIds.DEFAULT_RENDERER_SETTINGS, "Settings/Rendering", "Renderer Settings", ApplyRendererDefaults);

    public Task EnsurePhysicsMaterial() =>
        EnsureCreated("PhysicsMaterial", SpecialAssetIds.DEFAULT_PHYSICS_MATERIAL, "Settings/Physics", "Default Physics Material");

    public Task EnsurePhysicsSettings() =>
        EnsureCreated("PhysicsProjectSettings", SpecialAssetIds.PHYSICS_SETTINGS, "Settings/Physics", "Physics Settings");

    private static void ApplyRendererDefaults(DataAsset asset)
    {
        asset.GetProperty("_directionalShadowDistance").Value = 50f;
        asset.GetProperty("_directionalShadowResolution").Value = 2048;
        asset.GetProperty("_directionalShadowCascades").Value = 4;
        asset.GetProperty("_shadowDistanceFadePercent").Value = 5f;

        // PC profile cascade boundaries at 6.15, 14.63 and 26.8 m, as percentages of 50 m.
        var splits = asset.GetProperty("_cascadeSplits4");
        splits.Value = new[] { 12.3f, 29.26f, 53.6f }
            .Select((split, index) => new SerializedProperty($"[{index}]", SerializedTypeEnum.Float, split, "f32", splits))
            .ToList();
    }

    private async Task EnsureCreated(string typeName, string assetId, string directory, string name, Action<DataAsset>? initialize = null)
    {
        var type = _types.GetDataAssetType(typeName) ?? throw new InvalidOperationException($"{typeName} type is not registered.");
        if (_assetRegistry.TryGetById(assetId, out var info))
        {
            if (info is not DataAssetInfo dataInfo || dataInfo.DataAssetTypeId != type.TypeId)
                throw new InvalidOperationException($"Default {typeName} ID belongs to a different asset type.");
            if (await _assets.Load<DataAsset>(assetId) == null)
                throw new InvalidOperationException($"Default {typeName} could not be loaded.");
            return;
        }

        var asset = new DataAsset(type.TypeId);
        if (!_schema.TryRefresh(asset)) throw new InvalidOperationException($"Default {typeName} schema could not be created.");
        initialize?.Invoke(asset);
        var uniqueName = PathNamingUtils.GetUniqueAssetName(_resources.GetProjectPath(directory), name, FileExtensions.ASSET);
        if (!await _creator.Create(asset, assetId, $"{directory}/{uniqueName}{FileExtensions.ASSET}"))
            throw new InvalidOperationException($"Default {typeName} creation failed.");
    }
}
