using System;
using System.Threading.Tasks;
using ReiEditor.Models.Resources.Client;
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
        EnsureCreated("RendererSettings", SpecialAssetIds.DEFAULT_RENDERER_SETTINGS, "Settings/Rendering", "Renderer Settings");

    public Task EnsurePhysicsMaterial() =>
        EnsureCreated("PhysicsMaterial", SpecialAssetIds.DEFAULT_PHYSICS_MATERIAL, "Settings/Physics", "Default Physics Material");

    public Task EnsurePhysicsSettings() =>
        EnsureCreated("PhysicsProjectSettings", SpecialAssetIds.PHYSICS_SETTINGS, "Settings/Physics", "Physics Settings");

    private async Task EnsureCreated(string typeName, string assetId, string directory, string name)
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
        var uniqueName = PathNamingUtils.GetUniqueAssetName(_resources.GetProjectPath(directory), name, FileExtensions.ASSET);
        if (!await _creator.Create(asset, assetId, $"{directory}/{uniqueName}{FileExtensions.ASSET}"))
            throw new InvalidOperationException($"Default {typeName} creation failed.");
    }
}
