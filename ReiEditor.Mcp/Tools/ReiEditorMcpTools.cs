using System.ComponentModel;
using System.Text.Json;
using ModelContextProtocol;
using ModelContextProtocol.Protocol;
using ModelContextProtocol.Server;
using ReiEditor.Mcp.Contracts;

namespace ReiEditor.Mcp.Tools;

[McpServerToolType]
public sealed class ReiEditorMcpTools
{
    private readonly IReiEditorGateway _gateway;

    [McpServerTool(Name = "rei_editor_get_command_state", Title = "Read Editor command state", ReadOnly = true, Destructive = false, Idempotent = true, OpenWorld = false, UseStructuredContent = true)]
    [Description("Reads isBusy, canUndo and canRedo from the shared Editor command service. Read-only; does not save, load or inspect native runtime values.")]
    public Task<ReiEditorCommandState> GetCommandState(CancellationToken cancellationToken) => Execute(() => _gateway.GetCommandStateAsync(cancellationToken));

    [McpServerTool(Name = "rei_editor_undo", Title = "Undo Editor command", ReadOnly = false, Destructive = false, Idempotent = false, OpenWorld = false, UseStructuredContent = true)]
    [Description("Undoes one applicable recorded Editor command through the same service as Ctrl+Z. Currently Rename is recorded. Returns updated command state; unavailable/busy/failed operations return errors. Does not save. Repeating the call undoes another entry; do not blindly retry after an uncertain transport result.")]
    public Task<ReiEditorCommandState> Undo(CancellationToken cancellationToken) => Execute(() => _gateway.UndoAsync(cancellationToken));

    [McpServerTool(Name = "rei_editor_redo", Title = "Redo Editor command", ReadOnly = false, Destructive = false, Idempotent = false, OpenWorld = false, UseStructuredContent = true)]
    [Description("Reapplies one applicable recorded Editor command through the same service as Ctrl+Y. Returns updated command state. Does not save; repeating the call replays another entry.")]
    public Task<ReiEditorCommandState> Redo(CancellationToken cancellationToken) => Execute(() => _gateway.RedoAsync(cancellationToken));

    public ReiEditorMcpTools(IReiEditorGateway gateway)
    {
        _gateway = gateway;
    }

    [McpServerTool(Name = "rei_editor_get_profiling_snapshot", Title = "Read native CPU profiling", ReadOnly = true, Destructive = false, Idempotent = true, OpenWorld = false, UseStructuredContent = true)]
    [Description("Copies native completed-frame CPU wall-clock aggregates. Never enables recording, starts capture, loads assets, or uses Editor caches. Status: ok, engine_unavailable, disabled, no_samples, session_changed, unsupported, read_failed. Recent contains up to 120 frames in a tumbling window; last_capture includes progress and completion/cancellation state. Draw counters exclude ImGui and direct project GL calls.")]
    public Task<JsonElement> GetProfilingSnapshot(CancellationToken cancellationToken, string source = "runtime", string view = "recent", string? expectedSessionId = null, int limit = 256)
    {
        return Execute(() => _gateway.GetProfilingSnapshotAsync(source, view, expectedSessionId, limit, cancellationToken));
    }

    [McpServerTool(Name = "rei_editor_start_profiling_capture", Title = "Capture native CPU profile", ReadOnly = false, Destructive = false, Idempotent = false, OpenWorld = false, UseStructuredContent = true)]
    [Description("Requests 1-3600 native frames starting next frame boundary. Returns sessionId/captureId and queued or busy; busy preserves current capture. Stop cancels pending capture. Read last_capture for progress/result. Does not save or change scene/assets.")]
    public Task<JsonElement> StartProfilingCapture(int frameCount, CancellationToken cancellationToken)
    {
        return Execute(() => _gateway.StartProfilingCaptureAsync(frameCount, cancellationToken));
    }

    [McpServerTool(Name = "rei_editor_get_selection_state", Title = "Read Rei entity selection", ReadOnly = true, Destructive = false, Idempotent = true, OpenWorld = false, UseStructuredContent = true)]
    [Description("Reads entity selection from explicit source: editor or runtime. Runtime reads native SelectedTag state without loading entities or falling back to Editor/cache. Returns status ok, engine_unavailable, or read_failed; selectedIds is null when unavailable.")]
    public Task<ReiSelectionState> GetSelectionState([Description("editor or runtime.")] string source, CancellationToken cancellationToken) =>
        Execute(() => _gateway.GetSelectionStateAsync(source, cancellationToken));

    [McpServerTool(Name = "rei_editor_set_entity_selection", Title = "Set Rei entity selection", ReadOnly = false, Destructive = false, Idempotent = true, OpenWorld = false, UseStructuredContent = true)]
    [Description("Replaces current selection through Editor SelectionService and native selection API. Empty array clears selection; duplicate ids are ignored. Validates entire set before mutation. Returns Editor state; read runtime independently to verify synchronization. Does not save scene.")]
    public Task<ReiSelectionState> SetEntitySelection([Description("Current-scene entity ids; empty array clears selection.")] int[] entityIds, CancellationToken cancellationToken) =>
        Execute(() => _gateway.SetEntitySelectionAsync(entityIds, cancellationToken));

    [McpServerTool(Name = "rei_editor_get_state", Title = "Get Rei editor state", ReadOnly = true, Destructive = false, Idempotent = true, OpenWorld = false, UseStructuredContent = true)]
    [Description("Returns active project, scene, engine, import, build, and automation-operation state. Call before other editor tools.")]
    public Task<ReiEditorState> GetState(CancellationToken cancellationToken)
    {
        return Execute(() => _gateway.GetStateAsync(cancellationToken));
    }

    [McpServerTool(Name = "rei_editor_select_asset", Title = "Select Rei asset", ReadOnly = false, Destructive = false, Idempotent = true, OpenWorld = false, UseStructuredContent = true)]
    [Description("Selects an asset in Project and Monitor using the normal Editor selection pipeline. Does not save or change asset values.")]
    public Task<ReiAssetSelection> SelectAsset([Description("Registered asset id.")] string assetId, CancellationToken cancellationToken)
    {
        return Execute(() => _gateway.SelectAssetAsync(assetId, cancellationToken));
    }

    [McpServerTool(Name = "rei_editor_get_asset_state", Title = "Read Rei asset state", ReadOnly = true, Destructive = false, Idempotent = true, OpenWorld = false, UseStructuredContent = true)]
    [Description("Reads serialized values from explicit source: editor or runtime. Runtime reads native state without loading assets or falling back to Editor. Status distinguishes loaded, unloaded, unsupported, engine_unavailable, read_failed, and too_large. Editor supports DataAsset and Material.")]
    public Task<ReiAssetState> GetAssetState([Description("Registered asset id.")] string assetId, [Description("editor or runtime.")] string source, CancellationToken cancellationToken)
    {
        return Execute(() => _gateway.GetAssetStateAsync(assetId, source, cancellationToken));
    }

    [McpServerTool(Name = "rei_editor_list_entities", Title = "List current scene entities", ReadOnly = true, Destructive = false, Idempotent = true, OpenWorld = false, UseStructuredContent = true)]
    [Description("Lists current scene hierarchy in display order, including entity ids, parent ids, depth, and attached behaviours.")]
    public Task<ReiEntityList> ListEntities(CancellationToken cancellationToken)
    {
        return Execute(() => _gateway.ListEntitiesAsync(cancellationToken));
    }

    [McpServerTool(Name = "rei_editor_get_entity", Title = "Inspect Rei entity", ReadOnly = true, Destructive = false, Idempotent = true, OpenWorld = false, UseStructuredContent = true)]
    [Description("Returns one current-scene entity with behaviour property types and JSON-compatible values.")]
    public Task<ReiEntityDetails> GetEntity(
        [Description("Stable entity id from rei_editor_list_entities.")] int entityId,
        CancellationToken cancellationToken)
    {
        return Execute(() => _gateway.GetEntityAsync(entityId, cancellationToken));
    }

    [McpServerTool(Name = "rei_editor_set_entity_parent", Title = "Move Rei entity", ReadOnly = false, Destructive = false, Idempotent = false, OpenWorld = false, UseStructuredContent = true)]
    [Description("Moves one current-scene entity through Editor EntityManagementService. parentId=0 moves to scene root; order is a non-negative insertion index. Requires running engine; rejects cycles. Returns accepted request, not runtime confirmation. Read Editor and native states separately. Does not save scene.")]
    public Task<ReiEntityParentResult> SetEntityParent(int entityId, int parentId, int order, CancellationToken cancellationToken) =>
        Execute(() => _gateway.SetEntityParentAsync(entityId, parentId, order, cancellationToken));

    [McpServerTool(Name = "rei_editor_rename_entity", Title = "Rename Rei entity", ReadOnly = false, Destructive = false, Idempotent = true, OpenWorld = false, UseStructuredContent = true)]
    [Description("Renames one entity in current scene. Change remains in editor state until rei_editor_save_project is called.")]
    public Task<ReiEntityMutationResult> RenameEntity(
        [Description("Stable entity id from rei_editor_list_entities.")] int entityId,
        [Description("New non-empty entity name, maximum 128 characters.")] string newName,
        CancellationToken cancellationToken)
    {
        return Execute(() => _gateway.RenameEntityAsync(entityId, newName, cancellationToken));
    }

    [McpServerTool(Name = "rei_editor_add_behaviour", Title = "Add Rei behaviour", ReadOnly = false, Destructive = false, Idempotent = true, OpenWorld = false, UseStructuredContent = true)]
    [Description("Adds a registered behaviour to one current-scene entity by type name. Existing behaviour is an unchanged success. Save project to persist change.")]
    public Task<ReiBehaviourMutationResult> AddBehaviour(
        [Description("Stable entity id from rei_editor_list_entities.")] int entityId,
        [Description("Registered C++ behaviour type name, for example SymbolGridBehaviour.")] string behaviourName,
        CancellationToken cancellationToken)
    {
        return Execute(() => _gateway.AddBehaviourAsync(entityId, behaviourName, cancellationToken));
    }

    [McpServerTool(Name = "rei_editor_delete_behaviour", Title = "Delete Rei behaviour", ReadOnly = false, Destructive = true, Idempotent = true, OpenWorld = false, UseStructuredContent = true)]
    [Description("Removes a registered behaviour from a scene entity through Inspector's component command. An absent behaviour is unchanged. Does not save the project.")]
    public Task<ReiBehaviourMutationResult> DeleteBehaviour(
        [Description("Scene entity ID.")] int entityId,
        [Description("Registered behaviour type name.")] string behaviourName,
        CancellationToken cancellationToken)
    {
        return Execute(() => _gateway.DeleteBehaviourAsync(entityId, behaviourName, cancellationToken));
    }

    [McpServerTool(Name = "rei_editor_set_behaviour_property", Title = "Set Rei behaviour property", ReadOnly = false, Destructive = false, Idempotent = true, OpenWorld = false, UseStructuredContent = true)]
    [Description("Sets one serialized behaviour property using a JSON-compatible value. Custom values accept partial objects; AssetRef values use {\"Id\":\"asset-guid\"}. Save project to persist change.")]
    public Task<ReiBehaviourPropertyMutationResult> SetBehaviourProperty(
        [Description("Stable entity id from rei_editor_list_entities.")] int entityId,
        [Description("Attached registered C++ behaviour type name.")] string behaviourName,
        [Description("Exact serialized property name returned by rei_editor_get_entity.")] string propertyName,
        [Description("JSON-compatible property value.")] JsonElement value,
        CancellationToken cancellationToken)
    {
        return Execute(() => _gateway.SetBehaviourPropertyAsync(entityId, behaviourName, propertyName, value, cancellationToken));
    }

    [McpServerTool(Name = "rei_editor_set_material_property", Title = "Set Rei material property", ReadOnly = false, Destructive = false, Idempotent = true, OpenWorld = false, UseStructuredContent = true)]
    [Description("Sets one shader-backed material property using a JSON-compatible value. Texture values use {\"Id\":\"asset-guid\"}. Save project to persist change.")]
    public Task<ReiMaterialPropertyMutationResult> SetMaterialProperty(
        [Description("Material asset id from its .meta file or editor asset data.")] string materialAssetId,
        [Description("Exact supported shader uniform name.")] string propertyName,
        [Description("JSON-compatible property value.")] JsonElement value,
        CancellationToken cancellationToken)
    {
        return Execute(() => _gateway.SetMaterialPropertyAsync(materialAssetId, propertyName, value, cancellationToken));
    }

    [McpServerTool(Name = "rei_editor_list_data_asset_types", Title = "List Rei DataAsset types", ReadOnly = true, Destructive = false, Idempotent = true, OpenWorld = false, UseStructuredContent = true)]
    [Description("Lists project C++ types marked with DATA_ASSET_BODY, stable numeric type ids, and serialized property schemas.")]
    public Task<ReiDataAssetTypeList> ListDataAssetTypes(CancellationToken cancellationToken)
    {
        return Execute(() => _gateway.ListDataAssetTypesAsync(cancellationToken));
    }

    [McpServerTool(Name = "rei_editor_list_data_assets", Title = "List Rei DataAssets", ReadOnly = true, Destructive = false, Idempotent = true, OpenWorld = false, UseStructuredContent = true)]
    [Description("Lists DataAsset instances in current project with asset ids, native type ids, type names, and project-relative paths.")]
    public Task<ReiDataAssetList> ListDataAssets(CancellationToken cancellationToken)
    {
        return Execute(() => _gateway.ListDataAssetsAsync(cancellationToken));
    }

    [McpServerTool(Name = "rei_editor_create_data_asset", Title = "Create Rei DataAsset", ReadOnly = false, Destructive = false, Idempotent = false, OpenWorld = false, UseStructuredContent = true)]
    [Description("Creates one DataAsset instance from a registered DATA_ASSET_BODY type. Path is relative to Project directory and must end with .asset.")]
    public Task<ReiDataAssetCreationResult> CreateDataAsset([Description("Registered C++ DataAsset type name from rei_editor_list_data_asset_types.")] string typeName, [Description("Path relative to Project directory, for example Assets/Config/SymbolAtlas.asset.")] string projectPath, CancellationToken cancellationToken)
    {
        return Execute(() => _gateway.CreateDataAssetAsync(typeName, projectPath, cancellationToken));
    }

    [McpServerTool(Name = "rei_editor_get_data_asset", Title = "Inspect Rei DataAsset", ReadOnly = true, Destructive = false, Idempotent = true, OpenWorld = false, UseStructuredContent = true)]
    [Description("Returns one DataAsset instance with type, path, property types, and JSON-compatible values.")]
    public Task<ReiDataAssetDetails> GetDataAsset([Description("DataAsset id from rei_editor_list_data_assets or creation result.")] string assetId, CancellationToken cancellationToken)
    {
        return Execute(() => _gateway.GetDataAssetAsync(assetId, cancellationToken));
    }

    [McpServerTool(Name = "rei_editor_set_data_asset_property", Title = "Set Rei DataAsset property", ReadOnly = false, Destructive = false, Idempotent = true, OpenWorld = false, UseStructuredContent = true)]
    [Description("Sets one DataAsset property. Custom values accept partial objects; AssetRef values use {\"Id\":\"asset-guid\"}. Loaded native instances update immediately. Play-mode writes are session-only; persist by setting again in Editor mode and saving.")]
    public Task<ReiDataAssetPropertyMutationResult> SetDataAssetProperty([Description("DataAsset id from rei_editor_list_data_assets or creation result.")] string assetId, [Description("Exact serialized property name returned by rei_editor_get_data_asset.")] string propertyName, [Description("JSON-compatible property value.")] JsonElement value, CancellationToken cancellationToken)
    {
        return Execute(() => _gateway.SetDataAssetPropertyAsync(assetId, propertyName, value, cancellationToken));
    }

    [McpServerTool(Name = "rei_editor_open_scene", Title = "Open Rei scene", ReadOnly = false, Destructive = false, Idempotent = false, OpenWorld = false, UseStructuredContent = true)]
    [Description("Opens scene by asset ID or path relative to Project directory through SceneManagementService and native SceneManager. Returns operation ID. Unloads current scene; failed native load leaves empty scene. Does not save, build project, or restart engine/window/DLL. Poll get_operation; inspect Editor and runtime independently.")]
    public Task<ReiOperationInfo> OpenScene([Description("Scene asset ID or Project-relative .scene path.")] string scene, CancellationToken cancellationToken) =>
        Execute(() => _gateway.OpenSceneAsync(scene, cancellationToken));

    [McpServerTool(Name = "rei_editor_save_project", Title = "Save Rei project", ReadOnly = false, Destructive = true, Idempotent = true, OpenWorld = false, UseStructuredContent = true)]
    [Description("Synchronizes current scene from engine and saves dirty project assets. Rejected during play mode, build, or another save.")]
    public Task<ReiProjectSaveResult> SaveProject(CancellationToken cancellationToken)
    {
        return Execute(() => _gateway.SaveProjectAsync(cancellationToken));
    }

    [McpServerTool(Name = "rei_editor_refresh_assets", Title = "Refresh Rei project assets", ReadOnly = false, Destructive = true, Idempotent = true, OpenWorld = false, UseStructuredContent = true)]
    [Description("Starts full project asset reimport, metadata update, behaviour registry refresh, and shader refresh. Returns operation id immediately.")]
    public Task<ReiOperationInfo> RefreshAssets(CancellationToken cancellationToken)
    {
        return Execute(() => _gateway.StartAssetRefreshAsync(cancellationToken));
    }

    [McpServerTool(Name = "rei_editor_start_build", Title = "Build Rei project", ReadOnly = false, Destructive = true, Idempotent = true, OpenWorld = false, UseStructuredContent = true)]
    [Description("Starts project solution and/or asset build through Editor pipeline. Returns operation id immediately; poll rei_editor_get_operation.")]
    public Task<ReiOperationInfo> StartBuild(
        [Description("Build configuration: debug, editor_debug, release, or editor_release. Defaults to the active editor configuration.")] string? configuration = null,
        [Description("Rebuild solution even when build cache is current.")] bool forceSolutionRebuild = false,
        [Description("Clean solution outputs before compilation.")] bool forceCleanSolutionBuild = false,
        [Description("Rebuild all assets even when build cache is current.")] bool forceAssetRebuild = false,
        [Description("Compile project solution.")] bool buildSolution = true,
        [Description("Build project assets.")] bool buildAssets = true,
        CancellationToken cancellationToken = default)
    {
        var options = new ReiBuildOptions(
            configuration,
            forceSolutionRebuild,
            forceCleanSolutionBuild,
            forceAssetRebuild,
            buildSolution,
            buildAssets);
        return Execute(() => _gateway.StartBuildAsync(options, cancellationToken));
    }

    [McpServerTool(Name = "rei_editor_start_playmode", Title = "Start Rei play mode", ReadOnly = false, Destructive = false, Idempotent = true, OpenWorld = false, UseStructuredContent = true)]
    [Description("Starts save, incremental editor build, and play mode through Editor lifecycle. Returns operation id immediately.")]
    public Task<ReiOperationInfo> StartPlaymode(CancellationToken cancellationToken)
    {
        return Execute(() => _gateway.StartPlaymodeAsync(cancellationToken));
    }

    [McpServerTool(Name = "rei_editor_stop_playmode", Title = "Stop Rei play mode", ReadOnly = false, Destructive = false, Idempotent = true, OpenWorld = false, UseStructuredContent = true)]
    [Description("Stops active play mode. Editor mode restarts through existing Editor lifecycle. Returns operation id immediately.")]
    public Task<ReiOperationInfo> StopPlaymode(CancellationToken cancellationToken)
    {
        return Execute(() => _gateway.StopPlaymodeAsync(cancellationToken));
    }

    [McpServerTool(Name = "rei_editor_get_operation", Title = "Get Rei automation operation", ReadOnly = true, Destructive = false, Idempotent = true, OpenWorld = false, UseStructuredContent = true)]
    [Description("Returns current status, progress, timestamps, log count, and safe error for one refresh/build/play operation.")]
    public Task<ReiOperationInfo> GetOperation(
        [Description("Operation id returned by a start tool.")] string operationId,
        CancellationToken cancellationToken)
    {
        return Execute(() => _gateway.GetOperationAsync(operationId, cancellationToken));
    }

    [McpServerTool(Name = "rei_editor_cancel_operation", Title = "Cancel Rei automation operation", ReadOnly = false, Destructive = false, Idempotent = true, OpenWorld = false, UseStructuredContent = true)]
    [Description("Requests cancellation of active refresh/build/play operation. Some non-cancelable Editor phases finish before cancellation completes.")]
    public Task<ReiOperationInfo> CancelOperation(
        [Description("Operation id returned by a start tool.")] string operationId,
        CancellationToken cancellationToken)
    {
        return Execute(() => _gateway.CancelOperationAsync(operationId, cancellationToken));
    }

    [McpServerTool(Name = "rei_editor_get_logs", Title = "Get Rei editor logs", ReadOnly = true, Destructive = false, Idempotent = true, OpenWorld = false, UseStructuredContent = true)]
    [Description("Returns Editor and engine logs, optionally from one automation operation. Operation logs survive console clearing.")]
    public Task<ReiLogList> GetLogs(
        [Description("Optional operation id. Omit for current Editor console snapshot.")] string? operationId = null,
        [Description("Minimum level: debug, info, warning, or error.")] string minimumLevel = "debug",
        [Description("Maximum newest entries to return, from 1 to 500.")] int limit = 100,
        CancellationToken cancellationToken = default)
    {
        return Execute(() => _gateway.GetLogsAsync(operationId, minimumLevel, limit, cancellationToken));
    }

    [McpServerTool(Name = "rei_editor_send_input", Title = "Send native viewport input", ReadOnly = false, Destructive = true, Idempotent = false, OpenWorld = false, UseStructuredContent = true)]
    [Description("Runs 1-128 synthetic input events in Editor viewport, one per engine frame. Types: move, button_down, button_up, key_down, key_up, scroll, wait. X/Y are capture_frame pixels from top-left (scroll uses offsets); Code is mouse 0=left/1=right/2=middle or GLFW key code (W=87, Z=90, Y=89, LeftControl=341, LeftShift=340). Releases held inputs at end. Can invoke Editor shortcuts, including Delete and Ctrl+D. Does not move OS cursor, type text in Inspector, save, or set Transform directly. Completed means delivered; inspect native/Editor state independently.")]
    public Task<ReiViewportInputResult> SendInput(ReiViewportInputEvent[] events, CancellationToken cancellationToken) => Execute(() => _gateway.SendInputAsync(events, cancellationToken));

    [McpServerTool(Name = "rei_editor_drag_pointer", Title = "Drag native viewport pointer", ReadOnly = false, Destructive = false, Idempotent = false, OpenWorld = false, UseStructuredContent = true)]
    [Description("Left-button drag through native viewport input and gizmo hit testing. Coordinates are capture_frame pixels from top-left, with DPI conversion. Moves to start, presses, interpolates eight moves, releases. No Save. Does not drag Avalonia Hierarchy. Inspect resulting scene and history; do not retry blindly after timeout.")]
    public Task<ReiViewportInputResult> DragPointer(double fromX, double fromY, double toX, double toY, CancellationToken cancellationToken) => Execute(() => _gateway.DragPointerAsync(fromX, fromY, toX, toY, cancellationToken));

    [McpServerTool(Name = "rei_editor_capture_frame", Title = "Capture Rei engine frame", ReadOnly = true, Destructive = false, Idempotent = false, OpenWorld = false)]
    [Description("Captures final engine framebuffer after post-processing, UI, and debug overlay. Returns PNG image content and frame metadata.")]
    public async Task<CallToolResult> CaptureFrame(CancellationToken cancellationToken)
    {
        var frame = await Execute(() => _gateway.CaptureFrameAsync(cancellationToken));
        var metadata = JsonSerializer.Serialize(new
        {
            width = frame.Width,
            height = frame.Height,
            capturedAtUtc = frame.CapturedAtUtc,
            engineMode = frame.EngineMode
        });

        return new CallToolResult
        {
            Content =
            [
                new TextContentBlock { Text = metadata },
                ImageContentBlock.FromBytes(frame.PngData, "image/png")
            ],
            IsError = false
        };
    }

    private static async Task<T> Execute<T>(Func<Task<T>> operation)
    {
        try
        {
            return await operation();
        }
        catch (ReiMcpOperationException exception)
        {
            throw new McpException($"{exception.Code}: {exception.Message}");
        }
    }
}
