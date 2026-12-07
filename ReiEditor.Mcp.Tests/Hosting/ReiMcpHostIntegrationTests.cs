using System.Net;
using System.Text.Json;
using ModelContextProtocol.Client;
using ModelContextProtocol.Protocol;
using ReiEditor.Mcp.Configuration;
using ReiEditor.Mcp.Contracts;
using ReiEditor.Mcp.Hosting;

namespace ReiEditor.Mcp.Tests.Hosting;

public sealed class ReiMcpHostIntegrationTests
{
    private sealed class FakeEditorGateway : IReiEditorGateway
    {
        private static readonly DateTimeOffset NOW = new(2026, 7, 30, 12, 0, 0, TimeSpan.Zero);
        private static readonly byte[] PNG_DATA = Convert.FromBase64String("iVBORw0KGgoAAAANSUhEUgAAAAEAAAABCAQAAAC1HAwCAAAAC0lEQVR42mNk+A8AAQUBAScY42YAAAAASUVORK5CYII=");

        public IReadOnlyList<ReiViewportInputEvent>? InputEvents { get; private set; }
        public double[]? DragCoordinates { get; private set; }
        public int UndoCalls { get; private set; }
        public int RedoCalls { get; private set; }
        public int? RenamedEntityId { get; private set; }
        public string? RenamedEntityName { get; private set; }
        public ReiBuildOptions? BuildOptions { get; private set; }
        public int? AddedBehaviourEntityId { get; private set; }
        public string? AddedBehaviourName { get; private set; }
        public (int EntityId, string BehaviourName)? DeletedBehaviour { get; private set; }
        public string? SetPropertyBehaviourName { get; private set; }
        public string? SetPropertyName { get; private set; }
        public object? SetPropertyValue { get; private set; }
        public string? MaterialAssetId { get; private set; }
        public string? MaterialPropertyName { get; private set; }
        public object? MaterialPropertyValue { get; private set; }
        public string? CreatedDataAssetTypeName { get; private set; }
        public string? CreatedDataAssetProjectPath { get; private set; }
        public string? DataAssetId { get; private set; }
        public string? DataAssetPropertyName { get; private set; }
        public object? DataAssetPropertyValue { get; private set; }

        public Task<JsonElement> GetProfilingSnapshotAsync(string source, string view, string? expectedSessionId, int limit, CancellationToken cancellationToken)
        {
            return Task.FromResult(JsonSerializer.SerializeToElement(new { source, view, expectedSessionId, limit, status = "no_samples" }));
        }

        public Task<JsonElement> StartProfilingCaptureAsync(int frameCount, CancellationToken cancellationToken)
        {
            return Task.FromResult(JsonSerializer.SerializeToElement(new { status = "queued", frameCount, captureId = "1" }));
        }

        public Task<ReiSelectionState> GetSelectionStateAsync(string source, CancellationToken cancellationToken) =>
            Task.FromResult(new ReiSelectionState(source, "ok", new[] { 42 }));

        public Task<ReiSelectionState> SetEntitySelectionAsync(IReadOnlyList<int> entityIds, CancellationToken cancellationToken) =>
            Task.FromResult(new ReiSelectionState("editor", "ok", entityIds));

        public Task<ReiEditorState> GetStateAsync(CancellationToken cancellationToken)
        {
            return Task.FromResult(new ReiEditorState(
                ReiEditorStatus.READY,
                new ReiProjectInfo("Symbols", @"C:\Repos\Symbols", @"C:\Repos\Symbols\Symbols.rei_project", @"C:\Repos\Symbols\Symbols.sln"),
                new ReiSceneInfo("scene-1", "Main", 1),
                new ReiEngineInfo("running", "EditorMode"),
                new ReiAutomationState(false, false, null)));
        }

        public Task<ReiEditorCommandState> GetCommandStateAsync(CancellationToken cancellationToken) => Task.FromResult(new ReiEditorCommandState(false, true, false));
        public Task<ReiEditorCommandState> UndoAsync(CancellationToken cancellationToken)
        {
            UndoCalls++;
            return Task.FromResult(new ReiEditorCommandState(false, false, true));
        }
        public Task<ReiEditorCommandState> RedoAsync(CancellationToken cancellationToken)
        {
            RedoCalls++;
            return Task.FromResult(new ReiEditorCommandState(false, true, false));
        }

        public Task<ReiEntityList> ListEntitiesAsync(CancellationToken cancellationToken)
        {
            return Task.FromResult(new ReiEntityList("scene-1", "Main", [CreateEntitySummary("Grid")]));
        }

        public Task<ReiEntityDetails> GetEntityAsync(int entityId, CancellationToken cancellationToken)
        {
            if (entityId != 42) throw new ReiMcpOperationException("entity_not_found", $"Entity {entityId} does not exist.");

            return Task.FromResult(new ReiEntityDetails(
                42,
                "Grid",
                0,
                0,
                [new ReiBehaviourDetails(1, "Transform", [])]));
        }

        public Task<ReiEntityParentResult> SetEntityParentAsync(int entityId, int parentId, int order, CancellationToken cancellationToken) =>
            Task.FromResult(new ReiEntityParentResult(true, entityId, parentId, order));

        public Task<ReiEntityMutationResult> RenameEntityAsync(int entityId, string newName, CancellationToken cancellationToken)
        {
            RenamedEntityId = entityId;
            RenamedEntityName = newName;
            return Task.FromResult(new ReiEntityMutationResult(true, CreateEntitySummary(newName), "Entity renamed."));
        }

        public Task<ReiBehaviourMutationResult> AddBehaviourAsync(
            int entityId,
            string behaviourName,
            CancellationToken cancellationToken)
        {
            AddedBehaviourEntityId = entityId;
            AddedBehaviourName = behaviourName;
            return Task.FromResult(new ReiBehaviourMutationResult(
                true,
                CreateEntityDetails(behaviourName),
                "Behaviour added."));
        }

        public Task<ReiBehaviourMutationResult> DeleteBehaviourAsync(int entityId, string behaviourName, CancellationToken cancellationToken)
        {
            DeletedBehaviour = (entityId, behaviourName);
            var entity = CreateEntityDetails(behaviourName) with { Behaviours = [] };
            return Task.FromResult(new ReiBehaviourMutationResult(true, entity, "Behaviour removed."));
        }

        public Task<ReiBehaviourPropertyMutationResult> SetBehaviourPropertyAsync(
            int entityId,
            string behaviourName,
            string propertyName,
            object? value,
            CancellationToken cancellationToken)
        {
            SetPropertyBehaviourName = behaviourName;
            SetPropertyName = propertyName;
            SetPropertyValue = value;
            var property = new ReiPropertyDetails(propertyName, "Integer", "i32", 64);
            return Task.FromResult(new ReiBehaviourPropertyMutationResult(
                true,
                entityId,
                new ReiBehaviourDetails(5, behaviourName, [property]),
                property,
                "Behaviour property changed."));
        }

        public Task<ReiMaterialPropertyMutationResult> SetMaterialPropertyAsync(
            string materialAssetId,
            string propertyName,
            object? value,
            CancellationToken cancellationToken)
        {
            MaterialAssetId = materialAssetId;
            MaterialPropertyName = propertyName;
            MaterialPropertyValue = value;
            var property = new ReiPropertyDetails(
                propertyName,
                "Texture",
                "sampler2D",
                new Dictionary<string, object?> { ["Id"] = "texture-1" });
            return Task.FromResult(new ReiMaterialPropertyMutationResult(
                true,
                materialAssetId,
                "shader-1",
                property,
                true,
                "Material property changed."));
        }

        public Task<ReiDataAssetTypeList> ListDataAssetTypesAsync(CancellationToken cancellationToken)
        {
            return Task.FromResult(new ReiDataAssetTypeList(
                [new ReiDataAssetTypeDetails(7, "TestConfig", "Tests", [new ReiPropertySchema("_value", "Float", "f32")])]));
        }

        public Task<ReiDataAssetList> ListDataAssetsAsync(CancellationToken cancellationToken)
        {
            return Task.FromResult(new ReiDataAssetList(
                [new ReiDataAssetSummary("data-1", 7, "TestConfig", "DataAssets/TestConfig.asset")]));
        }

        public Task<ReiDataAssetCreationResult> CreateDataAssetAsync(string typeName, string projectPath, CancellationToken cancellationToken)
        {
            CreatedDataAssetTypeName = typeName;
            CreatedDataAssetProjectPath = projectPath;
            return Task.FromResult(new ReiDataAssetCreationResult(
                true,
                CreateDataAssetDetails("data-2", projectPath),
                "DataAsset created."));
        }

        public Task<ReiAssetSelection> SelectAssetAsync(string assetId, CancellationToken cancellationToken)
            => Task.FromResult(new ReiAssetSelection(assetId, "Config", true));

        public Task<ReiAssetState> GetAssetStateAsync(string assetId, string source, CancellationToken cancellationToken)
            => Task.FromResult(new ReiAssetState(assetId, source, source == "runtime" ? "unloaded" : "loaded",
                source == "runtime" ? null : JsonSerializer.SerializeToElement(new { _floatValue = 12.5 })));

        public Task<ReiDataAssetDetails> GetDataAssetAsync(string assetId, CancellationToken cancellationToken)
        {
            DataAssetId = assetId;
            return Task.FromResult(CreateDataAssetDetails(assetId, "DataAssets/TestConfig.asset"));
        }

        public Task<ReiDataAssetPropertyMutationResult> SetDataAssetPropertyAsync(string assetId, string propertyName, object? value, CancellationToken cancellationToken)
        {
            DataAssetId = assetId;
            DataAssetPropertyName = propertyName;
            DataAssetPropertyValue = value;
            var property = new ReiPropertyDetails(propertyName, "Float", "f32", 12.5);
            return Task.FromResult(new ReiDataAssetPropertyMutationResult(
                true,
                CreateDataAssetDetails(assetId, "DataAssets/TestConfig.asset"),
                property,
                true,
                "DataAsset property changed."));
        }

        public Task<ReiProjectSaveResult> SaveProjectAsync(CancellationToken cancellationToken)
        {
            return Task.FromResult(new ReiProjectSaveResult(true, NOW, "Project saved."));
        }

        public string? OpenedScene { get; private set; }
        public Task<ReiOperationInfo> OpenSceneAsync(string scene, CancellationToken cancellationToken)
        {
            OpenedScene = scene;
            return Task.FromResult(CreateOperation("scene-1", ReiOperationKinds.OPEN_SCENE));
        }

        public Task<ReiOperationInfo> StartAssetRefreshAsync(CancellationToken cancellationToken)
        {
            return Task.FromResult(CreateOperation("refresh-1", ReiOperationKinds.REFRESH_ASSETS));
        }

        public Task<ReiOperationInfo> StartBuildAsync(ReiBuildOptions options, CancellationToken cancellationToken)
        {
            BuildOptions = options;
            return Task.FromResult(CreateOperation("build-1", ReiOperationKinds.BUILD_PROJECT));
        }

        public Task<ReiOperationInfo> StartPlaymodeAsync(CancellationToken cancellationToken)
        {
            return Task.FromResult(CreateOperation("play-1", ReiOperationKinds.START_PLAYMODE));
        }

        public Task<ReiOperationInfo> StopPlaymodeAsync(CancellationToken cancellationToken)
        {
            return Task.FromResult(CreateOperation("stop-1", ReiOperationKinds.STOP_PLAYMODE));
        }

        public Task<ReiOperationInfo> GetOperationAsync(string operationId, CancellationToken cancellationToken)
        {
            return Task.FromResult(CreateOperation(operationId, ReiOperationKinds.BUILD_PROJECT));
        }

        public Task<ReiOperationInfo> CancelOperationAsync(string operationId, CancellationToken cancellationToken)
        {
            return Task.FromResult(CreateOperation(operationId, ReiOperationKinds.BUILD_PROJECT) with
            {
                Status = ReiOperationStatuses.CANCELED,
                Message = "Operation canceled.",
                CompletedAtUtc = NOW
            });
        }

        public Task<ReiLogList> GetLogsAsync(string? operationId, string minimumLevel, int limit, CancellationToken cancellationToken)
        {
            return Task.FromResult(new ReiLogList(
                operationId,
                1,
                false,
                [new ReiLogEntry(NOW, "editor", "info", "Build complete.", string.Empty)]));
        }

        public Task<ReiViewportInputResult> SendInputAsync(IReadOnlyList<ReiViewportInputEvent> events, CancellationToken cancellationToken)
        {
            InputEvents = events;
            return Task.FromResult(new ReiViewportInputResult("completed", events.Count));
        }
        public Task<ReiViewportInputResult> DragPointerAsync(double fromX, double fromY, double toX, double toY, CancellationToken cancellationToken)
        {
            DragCoordinates = [fromX, fromY, toX, toY];
            return Task.FromResult(new ReiViewportInputResult("completed", 11));
        }

        public Task<ReiFrameCapture> CaptureFrameAsync(CancellationToken cancellationToken)
        {
            return Task.FromResult(new ReiFrameCapture(PNG_DATA, 1, 1, NOW, "EditorMode"));
        }

        private static ReiOperationInfo CreateOperation(string id, string kind)
        {
            return new ReiOperationInfo(
                id,
                kind,
                ReiOperationStatuses.RUNNING,
                0.25,
                "Running.",
                NOW,
                NOW,
                null,
                1,
                null);
        }

        private static ReiEntitySummary CreateEntitySummary(string name)
        {
            return new ReiEntitySummary(42, name, 0, 0, 0, [new ReiBehaviourSummary(1, "Transform")]);
        }

        private static ReiDataAssetDetails CreateDataAssetDetails(string assetId, string projectPath)
        {
            return new ReiDataAssetDetails(
                assetId,
                7,
                "TestConfig",
                projectPath,
                [new ReiPropertyDetails("_value", "Float", "f32", 12.5)]);
        }

        private static ReiEntityDetails CreateEntityDetails(string behaviourName)
        {
            return new ReiEntityDetails(
                42,
                "Grid",
                0,
                0,
                [new ReiBehaviourDetails(5, behaviourName, [])]);
        }
    }

    [Fact]
    public async Task HostExposesHealthAndRejectsUntrustedHostHeader()
    {
        await using var host = CreateHost(new FakeEditorGateway());
        await host.StartAsync();

        using var httpClient = new HttpClient();
        using var healthResponse = await httpClient.GetAsync(new Uri(host.Endpoint!, ReiMcpOptions.HEALTH_PATH));
        Assert.Equal(HttpStatusCode.OK, healthResponse.StatusCode);
        Assert.Contains("\"status\":\"ok\"", await healthResponse.Content.ReadAsStringAsync());

        using var invalidHostRequest = new HttpRequestMessage(HttpMethod.Get, new Uri(host.Endpoint!, ReiMcpOptions.HEALTH_PATH));
        invalidHostRequest.Headers.Host = "attacker.example";
        using var invalidHostResponse = await httpClient.SendAsync(invalidHostRequest);
        Assert.Equal(HttpStatusCode.BadRequest, invalidHostResponse.StatusCode);
    }

    [Fact]
    public async Task McpClientListsAndCallsEditorToolsOverStreamableHttp()
    {
        var gateway = new FakeEditorGateway();
        await using var host = CreateHost(gateway);
        await host.StartAsync();

        await using var client = await CreateClient(host.Endpoint!);
        var tools = await client.ListToolsAsync();

        Assert.Equal(35, tools.Count);
        var opened = await client.CallToolAsync("rei_editor_open_scene", new Dictionary<string, object?> { ["scene"] = "Scenes/Other.scene" });
        Assert.False(opened.IsError ?? false);
        Assert.Equal("Scenes/Other.scene", gateway.OpenedScene);

        Assert.Contains(tools, x => x.Name == "rei_editor_get_state");
        Assert.Contains(tools, x => x.Name == "rei_editor_list_entities");
        Assert.Contains(tools, x => x.Name == "rei_editor_get_entity");
        Assert.Contains(tools, x => x.Name == "rei_editor_rename_entity");
        Assert.Contains(tools, x => x.Name == "rei_editor_add_behaviour");
        var deleteBehaviourTool = Assert.Single(tools, x => x.Name == "rei_editor_delete_behaviour");
        Assert.False(deleteBehaviourTool.ProtocolTool.Annotations?.ReadOnlyHint);
        Assert.True(deleteBehaviourTool.ProtocolTool.Annotations?.DestructiveHint);
        Assert.True(deleteBehaviourTool.ProtocolTool.Annotations?.IdempotentHint);
        Assert.False(deleteBehaviourTool.ProtocolTool.Annotations?.OpenWorldHint);
        Assert.Contains(tools, x => x.Name == "rei_editor_set_behaviour_property");
        Assert.Contains(tools, x => x.Name == "rei_editor_set_material_property");
        Assert.Contains(tools, x => x.Name == "rei_editor_list_data_asset_types");
        Assert.Contains(tools, x => x.Name == "rei_editor_list_data_assets");
        Assert.Contains(tools, x => x.Name == "rei_editor_create_data_asset");
        Assert.Contains(tools, x => x.Name == "rei_editor_get_data_asset");
        Assert.Contains(tools, x => x.Name == "rei_editor_set_data_asset_property");
        Assert.Contains(tools, x => x.Name == "rei_editor_save_project");
        Assert.Contains(tools, x => x.Name == "rei_editor_refresh_assets");
        Assert.Contains(tools, x => x.Name == "rei_editor_open_scene");
        Assert.Contains(tools, x => x.Name == "rei_editor_start_build");
        Assert.Contains(tools, x => x.Name == "rei_editor_start_playmode");
        Assert.Contains(tools, x => x.Name == "rei_editor_stop_playmode");
        Assert.Contains(tools, x => x.Name == "rei_editor_get_operation");
        Assert.Contains(tools, x => x.Name == "rei_editor_cancel_operation");
        Assert.Contains(tools, x => x.Name == "rei_editor_get_logs");
        Assert.Contains(tools, x => x.Name == "rei_editor_capture_frame");

        var stateTool = Assert.Single(tools, x => x.Name == "rei_editor_get_state");
        Assert.True(stateTool.ProtocolTool.Annotations?.ReadOnlyHint);
        Assert.False(stateTool.ProtocolTool.Annotations?.OpenWorldHint);

        var commandStateTool = Assert.Single(tools, x => x.Name == "rei_editor_get_command_state");
        Assert.True(commandStateTool.ProtocolTool.Annotations?.ReadOnlyHint);
        foreach (var name in new[] { "rei_editor_undo", "rei_editor_redo" })
        {
            var commandTool = Assert.Single(tools, x => x.Name == name);
            Assert.False(commandTool.ProtocolTool.Annotations?.ReadOnlyHint);
            Assert.False(commandTool.ProtocolTool.Annotations?.IdempotentHint);
            Assert.False(commandTool.ProtocolTool.Annotations?.DestructiveHint);
        }
        var commandState = await client.CallToolAsync("rei_editor_get_command_state", cancellationToken: CancellationToken.None);
        Assert.NotEqual(true, commandState.IsError);
        Assert.Contains("\"canUndo\":true", GetText(commandState));
        Assert.NotEqual(true, (await client.CallToolAsync("rei_editor_undo", cancellationToken: CancellationToken.None)).IsError);
        Assert.NotEqual(true, (await client.CallToolAsync("rei_editor_redo", cancellationToken: CancellationToken.None)).IsError);
        Assert.Equal(1, gateway.UndoCalls);
        Assert.Equal(1, gateway.RedoCalls);

        var saveTool = Assert.Single(tools, x => x.Name == "rei_editor_save_project");
        Assert.False(saveTool.ProtocolTool.Annotations?.ReadOnlyHint);
        Assert.True(saveTool.ProtocolTool.Annotations?.DestructiveHint);
        Assert.True(saveTool.ProtocolTool.Annotations?.IdempotentHint);
        Assert.False(saveTool.ProtocolTool.Annotations?.OpenWorldHint);

        var captureTool = Assert.Single(tools, x => x.Name == "rei_editor_capture_frame");
        Assert.True(captureTool.ProtocolTool.Annotations?.ReadOnlyHint);
        Assert.False(captureTool.ProtocolTool.Annotations?.IdempotentHint);

        var stateResult = await client.CallToolAsync("rei_editor_get_state", cancellationToken: CancellationToken.None);
        Assert.NotEqual(true, stateResult.IsError);
        Assert.Contains("\"status\":\"ready\"", GetText(stateResult));
        Assert.Contains("\"isImporting\":false", GetText(stateResult));
        Assert.Contains("\"activeOperation\":null", GetText(stateResult));

        var renameResult = await client.CallToolAsync(
            "rei_editor_rename_entity",
            new Dictionary<string, object?>
            {
                ["entityId"] = 42,
                ["newName"] = "Symbols Grid"
            },
            cancellationToken: CancellationToken.None);

        Assert.NotEqual(true, renameResult.IsError);
        Assert.Equal(42, gateway.RenamedEntityId);
        Assert.Equal("Symbols Grid", gateway.RenamedEntityName);

        var addBehaviourResult = await client.CallToolAsync(
            "rei_editor_add_behaviour",
            new Dictionary<string, object?>
            {
                ["entityId"] = 42,
                ["behaviourName"] = "SymbolGridBehaviour"
            },
            cancellationToken: CancellationToken.None);

        Assert.NotEqual(true, addBehaviourResult.IsError);
        Assert.Equal(42, gateway.AddedBehaviourEntityId);
        Assert.Equal("SymbolGridBehaviour", gateway.AddedBehaviourName);

        var deleteBehaviourResult = await client.CallToolAsync(
            "rei_editor_delete_behaviour",
            new Dictionary<string, object?> { ["entityId"] = 42, ["behaviourName"] = "SymbolGridBehaviour" },
            cancellationToken: CancellationToken.None);
        Assert.NotEqual(true, deleteBehaviourResult.IsError);
        Assert.Equal((42, "SymbolGridBehaviour"), gateway.DeletedBehaviour);
        Assert.Contains("\"changed\":true", GetText(deleteBehaviourResult));
        Assert.Contains("\"behaviours\":[]", GetText(deleteBehaviourResult));

        var setPropertyResult = await client.CallToolAsync(
            "rei_editor_set_behaviour_property",
            new Dictionary<string, object?>
            {
                ["entityId"] = 42,
                ["behaviourName"] = "SymbolGridBehaviour",
                ["propertyName"] = "_columns",
                ["value"] = 64
            },
            cancellationToken: CancellationToken.None);

        Assert.NotEqual(true, setPropertyResult.IsError);
        Assert.Equal("SymbolGridBehaviour", gateway.SetPropertyBehaviourName);
        Assert.Equal("_columns", gateway.SetPropertyName);
        var propertyValue = Assert.IsType<JsonElement>(gateway.SetPropertyValue);
        Assert.Equal(64, propertyValue.GetInt32());
        Assert.Contains("\"value\":64", GetText(setPropertyResult));

        var setMaterialResult = await client.CallToolAsync(
            "rei_editor_set_material_property",
            new Dictionary<string, object?>
            {
                ["materialAssetId"] = "material-1",
                ["propertyName"] = "_MainTex",
                ["value"] = new Dictionary<string, object?> { ["Id"] = "texture-1" }
            },
            cancellationToken: CancellationToken.None);

        Assert.NotEqual(true, setMaterialResult.IsError);
        Assert.Equal("material-1", gateway.MaterialAssetId);
        Assert.Equal("_MainTex", gateway.MaterialPropertyName);
        var materialValue = Assert.IsType<JsonElement>(gateway.MaterialPropertyValue);
        Assert.Equal("texture-1", materialValue.GetProperty("Id").GetString());
        Assert.Contains("\"runtimeSynced\":true", GetText(setMaterialResult));

        var dataAssetTypesResult = await client.CallToolAsync(
            "rei_editor_list_data_asset_types",
            cancellationToken: CancellationToken.None);
        Assert.NotEqual(true, dataAssetTypesResult.IsError);
        Assert.Contains("\"name\":\"TestConfig\"", GetText(dataAssetTypesResult));

        var dataAssetsResult = await client.CallToolAsync(
            "rei_editor_list_data_assets",
            cancellationToken: CancellationToken.None);
        Assert.NotEqual(true, dataAssetsResult.IsError);
        Assert.Contains("\"assetId\":\"data-1\"", GetText(dataAssetsResult));

        var createDataAssetResult = await client.CallToolAsync(
            "rei_editor_create_data_asset",
            new Dictionary<string, object?>
            {
                ["typeName"] = "TestConfig",
                ["projectPath"] = "DataAssets/Created.asset"
            },
            cancellationToken: CancellationToken.None);

        Assert.NotEqual(true, createDataAssetResult.IsError);
        Assert.Equal("TestConfig", gateway.CreatedDataAssetTypeName);
        Assert.Equal("DataAssets/Created.asset", gateway.CreatedDataAssetProjectPath);

        var getDataAssetResult = await client.CallToolAsync(
            "rei_editor_get_data_asset",
            new Dictionary<string, object?> { ["assetId"] = "data-2" },
            cancellationToken: CancellationToken.None);

        Assert.NotEqual(true, getDataAssetResult.IsError);
        Assert.Equal("data-2", gateway.DataAssetId);
        Assert.Contains("\"typeName\":\"TestConfig\"", GetText(getDataAssetResult));

        var setDataAssetResult = await client.CallToolAsync(
            "rei_editor_set_data_asset_property",
            new Dictionary<string, object?>
            {
                ["assetId"] = "data-2",
                ["propertyName"] = "_value",
                ["value"] = 12.5
            },
            cancellationToken: CancellationToken.None);

        Assert.NotEqual(true, setDataAssetResult.IsError);
        Assert.Equal("data-2", gateway.DataAssetId);
        Assert.Equal("_value", gateway.DataAssetPropertyName);
        var dataAssetValue = Assert.IsType<JsonElement>(gateway.DataAssetPropertyValue);
        Assert.Equal(12.5, dataAssetValue.GetDouble());
        Assert.Contains("\"runtimeSynced\":true", GetText(setDataAssetResult));

        var buildResult = await client.CallToolAsync(
            "rei_editor_start_build",
            new Dictionary<string, object?>
            {
                ["configuration"] = ReiBuildConfigurations.EDITOR_RELEASE,
                ["forceSolutionRebuild"] = true,
                ["buildAssets"] = false
            },
            cancellationToken: CancellationToken.None);

        Assert.NotEqual(true, buildResult.IsError);
        Assert.Contains("\"id\":\"build-1\"", GetText(buildResult));
        Assert.Contains("\"completedAtUtc\":null", GetText(buildResult));
        Assert.Contains("\"error\":null", GetText(buildResult));
        Assert.Equal(ReiBuildConfigurations.EDITOR_RELEASE, gateway.BuildOptions?.Configuration);
        Assert.True(gateway.BuildOptions?.ForceSolutionRebuild);
        Assert.False(gateway.BuildOptions?.BuildAssets);

        var defaultBuild = await client.CallToolAsync("rei_editor_start_build", cancellationToken: CancellationToken.None);
        Assert.NotEqual(true, defaultBuild.IsError);
        Assert.Null(Assert.IsType<ReiBuildOptions>(gateway.BuildOptions).Configuration);

        var logsResult = await client.CallToolAsync(
            "rei_editor_get_logs",
            new Dictionary<string, object?> { ["operationId"] = "build-1" },
            cancellationToken: CancellationToken.None);
        Assert.NotEqual(true, logsResult.IsError);
        Assert.Contains("Build complete", GetText(logsResult));
    }

    [Fact]
    public async Task CaptureFrameReturnsMetadataAndPngImageContent()
    {
        await using var host = CreateHost(new FakeEditorGateway());
        await host.StartAsync();
        await using var client = await CreateClient(host.Endpoint!);

        var result = await client.CallToolAsync("rei_editor_capture_frame", cancellationToken: CancellationToken.None);

        Assert.NotEqual(true, result.IsError);
        Assert.Contains("\"width\":1", GetText(result));
        var image = Assert.Single(result.Content.OfType<ImageContentBlock>());
        Assert.Equal("image/png", image.MimeType);
        Assert.Equal(new byte[] {137, 80, 78, 71, 13, 10, 26, 10}, image.DecodedData.Span[..8].ToArray());
    }

    [Fact]
    public async Task McpToolReturnsSafeDomainErrorToClient()
    {
        await using var host = CreateHost(new FakeEditorGateway());
        await host.StartAsync();
        await using var client = await CreateClient(host.Endpoint!);

        var result = await client.CallToolAsync(
            "rei_editor_get_entity",
            new Dictionary<string, object?> { ["entityId"] = 999 },
            cancellationToken: CancellationToken.None);

        Assert.True(result.IsError);
        Assert.Contains("entity_not_found", GetText(result));
        Assert.Contains("Entity 999 does not exist", GetText(result));
    }

    [Fact]
    public async Task AssetSelectionAndInspectionPreserveSourceOverTransport()
    {
        await using var host = CreateHost(new FakeEditorGateway());
        await host.StartAsync();
        await using var client = await CreateClient(host.Endpoint!);
        var selected = await client.CallToolAsync("rei_editor_select_asset", new Dictionary<string, object?> { ["assetId"] = "config" });
        Assert.False(selected.IsError == true);
        Assert.Contains("\"assetId\":\"config\"", GetText(selected));
        foreach (var source in new[] { "editor", "runtime" })
        {
            var result = await client.CallToolAsync("rei_editor_get_asset_state", new Dictionary<string, object?> { ["assetId"] = "config", ["source"] = source });
            Assert.False(result.IsError == true);
            using var document = JsonDocument.Parse(GetText(result));
            Assert.Equal(source, document.RootElement.GetProperty("source").GetString());
            Assert.Equal(source == "runtime" ? "unloaded" : "loaded", document.RootElement.GetProperty("status").GetString());
        }
    }

    [Fact]
    public async Task ProfilingToolsExposeReadAndExplicitCaptureContracts()
    {
        await using var host = CreateHost(new FakeEditorGateway());
        await host.StartAsync();
        await using var client = await CreateClient(host.Endpoint!);
        var tools = await client.ListToolsAsync();
        var read = Assert.Single(tools, tool => tool.Name == "rei_editor_get_profiling_snapshot");
        Assert.True(read.ProtocolTool.Annotations?.ReadOnlyHint);
        var capture = Assert.Single(tools, tool => tool.Name == "rei_editor_start_profiling_capture");
        Assert.False(capture.ProtocolTool.Annotations?.ReadOnlyHint);
        Assert.False(capture.ProtocolTool.Annotations?.IdempotentHint);
        var result = await client.CallToolAsync("rei_editor_get_profiling_snapshot", new Dictionary<string, object?>
        {
            ["source"] = "runtime", ["view"] = "last_capture", ["expectedSessionId"] = "123", ["limit"] = 8
        });
        Assert.False(result.IsError == true);
        using var document = JsonDocument.Parse(GetText(result));
        Assert.Equal("runtime", document.RootElement.GetProperty("source").GetString());
        Assert.Equal("last_capture", document.RootElement.GetProperty("view").GetString());
        Assert.Equal("123", document.RootElement.GetProperty("expectedSessionId").GetString());
        Assert.Equal(8, document.RootElement.GetProperty("limit").GetInt32());
        var started = await client.CallToolAsync("rei_editor_start_profiling_capture", new Dictionary<string, object?> { ["frameCount"] = 240 });
        Assert.Contains("\"frameCount\":240", GetText(started));
    }

    [Fact]
    public async Task SelectionToolsTransportExplicitSourcesAndEmptySets()
    {
        await using var host = CreateHost(new FakeEditorGateway());
        await host.StartAsync();
        await using var client = await CreateClient(host.Endpoint!);
        var tools = await client.ListToolsAsync();
        var read = Assert.Single(tools, tool => tool.Name == "rei_editor_get_selection_state");
        Assert.True(read.ProtocolTool.Annotations?.ReadOnlyHint);
        var write = Assert.Single(tools, tool => tool.Name == "rei_editor_set_entity_selection");
        Assert.False(write.ProtocolTool.Annotations?.ReadOnlyHint);
        Assert.False(write.ProtocolTool.Annotations?.DestructiveHint);
        Assert.True(write.ProtocolTool.Annotations?.IdempotentHint);

        foreach (var source in new[] { "editor", "runtime" })
        {
            var result = await client.CallToolAsync(read.Name, new Dictionary<string, object?> { ["source"] = source });
            Assert.NotEqual(true, result.IsError);
            using var packet = JsonDocument.Parse(GetText(result));
            Assert.Equal(source, packet.RootElement.GetProperty("source").GetString());
            Assert.Equal(42, packet.RootElement.GetProperty("selectedIds")[0].GetInt32());
        }
        var cleared = await client.CallToolAsync(write.Name, new Dictionary<string, object?> { ["entityIds"] = Array.Empty<int>() });
        Assert.NotEqual(true, cleared.IsError);
        using var state = JsonDocument.Parse(GetText(cleared));
        Assert.Equal(0, state.RootElement.GetProperty("selectedIds").GetArrayLength());
        var selected = await client.CallToolAsync(write.Name, new Dictionary<string, object?> { ["entityIds"] = new[] { 2, 1 } });
        Assert.NotEqual(true, selected.IsError);
        using var selectedState = JsonDocument.Parse(GetText(selected));
        Assert.Equal(new[] { 2, 1 }, selectedState.RootElement.GetProperty("selectedIds").EnumerateArray().Select(id => id.GetInt32()));
    }

    [Fact]
    public async Task ReparentToolPreservesRootAndInsertionOrderOverTransport()
    {
        await using var host = CreateHost(new FakeEditorGateway());
        await host.StartAsync();
        await using var client = await CreateClient(host.Endpoint!);
        var tool = Assert.Single(await client.ListToolsAsync(), tool => tool.Name == "rei_editor_set_entity_parent");
        Assert.False(tool.ProtocolTool.Annotations?.ReadOnlyHint);
        Assert.False(tool.ProtocolTool.Annotations?.DestructiveHint);
        Assert.False(tool.ProtocolTool.Annotations?.IdempotentHint);
        foreach (var parentId in new[] { 0, 42 })
        {
            var result = await client.CallToolAsync(tool.Name, new Dictionary<string, object?>
            {
                ["entityId"] = 7, ["parentId"] = parentId, ["order"] = int.MaxValue
            });
            Assert.NotEqual(true, result.IsError);
            using var packet = JsonDocument.Parse(GetText(result));
            Assert.True(packet.RootElement.GetProperty("accepted").GetBoolean());
            Assert.Equal(7, packet.RootElement.GetProperty("entityId").GetInt32());
            Assert.Equal(parentId, packet.RootElement.GetProperty("parentId").GetInt32());
            Assert.Equal(int.MaxValue, packet.RootElement.GetProperty("order").GetInt32());
        }
    }

    [Fact]
    public async Task ViewportInputTransportPreservesEventsCoordinatesAndNonIdempotentContract()
    {
        var gateway = new FakeEditorGateway();
        await using var host = CreateHost(gateway);
        await host.StartAsync();
        await using var client = await CreateClient(host.Endpoint!);
        var tools = await client.ListToolsAsync();
        foreach (var name in new[] { "rei_editor_send_input", "rei_editor_drag_pointer" })
        {
            var tool = Assert.Single(tools, tool => tool.Name == name);
            Assert.False(tool.ProtocolTool.Annotations?.ReadOnlyHint);
            Assert.False(tool.ProtocolTool.Annotations?.IdempotentHint);
            Assert.Equal(name == "rei_editor_send_input", tool.ProtocolTool.Annotations?.DestructiveHint);
        }
        var events = new[] { new ReiViewportInputEvent("move", 12.5, 34.25), new ReiViewportInputEvent("key_down", Code: 341), new ReiViewportInputEvent("key_up", Code: 341) };
        var input = await client.CallToolAsync("rei_editor_send_input", new Dictionary<string, object?> { ["events"] = events });
        Assert.NotEqual(true, input.IsError);
        Assert.Equal(events, gateway.InputEvents);
        using var packet = JsonDocument.Parse(GetText(input));
        Assert.Equal("completed", packet.RootElement.GetProperty("status").GetString());
        var drag = await client.CallToolAsync("rei_editor_drag_pointer", new Dictionary<string, object?> { ["fromX"] = 10.5, ["fromY"] = 20.25, ["toX"] = 42, ["toY"] = 65 });
        Assert.NotEqual(true, drag.IsError);
        Assert.Equal(new double[] { 10.5, 20.25, 42, 65 }, gateway.DragCoordinates);
    }

    private static ReiMcpHost CreateHost(IReiEditorGateway gateway)
    {
        return new ReiMcpHost(new ReiMcpOptions { Port = 0 }, gateway);
    }

    private static async Task<McpClient> CreateClient(Uri endpoint)
    {
        var transport = new HttpClientTransport(new HttpClientTransportOptions
        {
            Endpoint = endpoint,
            TransportMode = HttpTransportMode.StreamableHttp
        });

        return await McpClient.CreateAsync(transport, cancellationToken: CancellationToken.None);
    }

    private static string GetText(CallToolResult result)
    {
        return string.Join("\n", result.Content.OfType<TextContentBlock>().Select(x => x.Text));
    }
}
