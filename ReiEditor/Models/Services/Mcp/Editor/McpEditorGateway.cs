using System.Threading;
using System.Threading.Tasks;
using ReiEditor.Mcp.Contracts;

namespace ReiEditor.Models.Services.Mcp.Editor;

internal sealed class McpEditorGateway : IReiEditorGateway
{
    private readonly IMcpEditorSessionAccessor _sessionAccessor;
    private readonly IEditorThreadDispatcher _dispatcher;

    public McpEditorGateway(IMcpEditorSessionAccessor sessionAccessor, IEditorThreadDispatcher dispatcher)
    {
        _sessionAccessor = sessionAccessor;
        _dispatcher = dispatcher;
    }

    public Task<System.Text.Json.JsonElement> GetProfilingSnapshotAsync(string source, string view, string? expectedSessionId, int limit, CancellationToken cancellationToken)
    {
        return _dispatcher.InvokeAsync(() => GetRequiredSession().GetProfilingSnapshot(source, view, expectedSessionId, limit), cancellationToken);
    }

    public Task<System.Text.Json.JsonElement> StartProfilingCaptureAsync(int frameCount, CancellationToken cancellationToken)
    {
        return _dispatcher.InvokeAsync(() => GetRequiredSession().StartProfilingCapture(frameCount), cancellationToken);
    }

    public Task<ReiViewportInputResult> SendInputAsync(System.Collections.Generic.IReadOnlyList<ReiViewportInputEvent> events, CancellationToken cancellationToken) =>
        _dispatcher.InvokeTaskAsync(() => GetRequiredSession().SendInputAsync(events, cancellationToken), cancellationToken);

    public Task<ReiViewportInputResult> DragPointerAsync(double fromX, double fromY, double toX, double toY, CancellationToken cancellationToken) =>
        _dispatcher.InvokeTaskAsync(() => GetRequiredSession().DragPointerAsync(fromX, fromY, toX, toY, cancellationToken), cancellationToken);

    public Task<ReiSelectionState> GetSelectionStateAsync(string source, CancellationToken cancellationToken) =>
        _dispatcher.InvokeAsync(() => GetRequiredSession().GetSelectionState(source), cancellationToken);

    public Task<ReiSelectionState> SetEntitySelectionAsync(System.Collections.Generic.IReadOnlyList<int> entityIds, CancellationToken cancellationToken) =>
        _dispatcher.InvokeAsync(() => GetRequiredSession().SetEntitySelection(entityIds), cancellationToken);

    public Task<ReiEditorState> GetStateAsync(CancellationToken cancellationToken)
    {
        return _dispatcher.InvokeAsync(() =>
        {
            return _sessionAccessor.TryGetSession(out var session)
                ? session!.GetState()
                : new ReiEditorState(ReiEditorStatus.PROJECT_MANAGEMENT, null, null, null, null);
        }, cancellationToken);
    }

    public Task<ReiEditorCommandState> GetCommandStateAsync(CancellationToken cancellationToken) =>
        _dispatcher.InvokeAsync(() => GetRequiredSession().GetCommandState(), cancellationToken);

    public Task<ReiEditorCommandState> UndoAsync(CancellationToken cancellationToken) =>
        _dispatcher.InvokeTaskAsync(() => GetRequiredSession().UndoAsync(), cancellationToken);

    public Task<ReiEditorCommandState> RedoAsync(CancellationToken cancellationToken) =>
        _dispatcher.InvokeTaskAsync(() => GetRequiredSession().RedoAsync(), cancellationToken);

    public Task<ReiEntityList> ListEntitiesAsync(CancellationToken cancellationToken)
    {
        return _dispatcher.InvokeAsync(() => GetRequiredSession().ListEntities(), cancellationToken);
    }

    public Task<ReiEntityDetails> GetEntityAsync(int entityId, CancellationToken cancellationToken)
    {
        return _dispatcher.InvokeAsync(() => GetRequiredSession().GetEntity(entityId), cancellationToken);
    }

    public Task<ReiEntityParentResult> SetEntityParentAsync(int entityId, int parentId, int order, CancellationToken cancellationToken) =>
        _dispatcher.InvokeAsync(() => GetRequiredSession().SetEntityParent(entityId, parentId, order), cancellationToken);

    public Task<ReiEntityMutationResult> RenameEntityAsync(int entityId, string newName, CancellationToken cancellationToken)
    {
        return _dispatcher.InvokeTaskAsync(() => GetRequiredSession().RenameEntityAsync(entityId, newName), cancellationToken);
    }

    public Task<ReiBehaviourMutationResult> AddBehaviourAsync(int entityId, string behaviourName, CancellationToken cancellationToken)
    {
        return _dispatcher.InvokeAsync(() => GetRequiredSession().AddBehaviour(entityId, behaviourName), cancellationToken);
    }

    public Task<ReiBehaviourMutationResult> DeleteBehaviourAsync(int entityId, string behaviourName, CancellationToken cancellationToken) =>
        _dispatcher.InvokeTaskAsync(() => GetRequiredSession().DeleteBehaviourAsync(entityId, behaviourName), cancellationToken);

    public Task<ReiBehaviourPropertyMutationResult> SetBehaviourPropertyAsync(
        int entityId,
        string behaviourName,
        string propertyName,
        object? value,
        CancellationToken cancellationToken)
    {
        return _dispatcher.InvokeAsync(
            () => GetRequiredSession().SetBehaviourProperty(entityId, behaviourName, propertyName, value),
            cancellationToken);
    }

    public Task<ReiMaterialPropertyMutationResult> SetMaterialPropertyAsync(
        string materialAssetId,
        string propertyName,
        object? value,
        CancellationToken cancellationToken)
    {
        return _dispatcher.InvokeTaskAsync(
            () => GetRequiredSession().SetMaterialPropertyAsync(materialAssetId, propertyName, value),
            cancellationToken);
    }

    public Task<ReiDataAssetTypeList> ListDataAssetTypesAsync(CancellationToken cancellationToken)
    {
        return _dispatcher.InvokeAsync(() => GetRequiredSession().ListDataAssetTypes(), cancellationToken);
    }

    public Task<ReiDataAssetList> ListDataAssetsAsync(CancellationToken cancellationToken)
    {
        return _dispatcher.InvokeAsync(() => GetRequiredSession().ListDataAssets(), cancellationToken);
    }

    public Task<ReiDataAssetCreationResult> CreateDataAssetAsync(string typeName, string projectPath, CancellationToken cancellationToken)
    {
        return _dispatcher.InvokeTaskAsync(
            () => GetRequiredSession().CreateDataAssetAsync(typeName, projectPath),
            cancellationToken);
    }

    public Task<ReiAssetSelection> SelectAssetAsync(string assetId, CancellationToken cancellationToken)
    {
        return _dispatcher.InvokeAsync(() => GetRequiredSession().SelectAsset(assetId), cancellationToken);
    }

    public Task<ReiAssetState> GetAssetStateAsync(string assetId, string source, CancellationToken cancellationToken)
    {
        return _dispatcher.InvokeTaskAsync(() => GetRequiredSession().GetAssetStateAsync(assetId, source), cancellationToken);
    }

    public Task<ReiDataAssetDetails> GetDataAssetAsync(string assetId, CancellationToken cancellationToken)
    {
        return _dispatcher.InvokeTaskAsync(
            () => GetRequiredSession().GetDataAssetAsync(assetId),
            cancellationToken);
    }

    public Task<ReiDataAssetPropertyMutationResult> SetDataAssetPropertyAsync(string assetId, string propertyName, object? value, CancellationToken cancellationToken)
    {
        return _dispatcher.InvokeTaskAsync(
            () => GetRequiredSession().SetDataAssetPropertyAsync(assetId, propertyName, value),
            cancellationToken);
    }

    public Task<ReiProjectSaveResult> SaveProjectAsync(CancellationToken cancellationToken)
    {
        return _dispatcher.InvokeTaskAsync(() => GetRequiredSession().SaveProjectAsync(), cancellationToken);
    }

    public Task<ReiOperationInfo> OpenSceneAsync(string scene, CancellationToken cancellationToken) =>
        _dispatcher.InvokeAsync(() => GetRequiredSession().OpenScene(scene), cancellationToken);

    public Task<ReiOperationInfo> StartAssetRefreshAsync(CancellationToken cancellationToken)
    {
        return _dispatcher.InvokeAsync(() => GetRequiredSession().StartAssetRefresh(), cancellationToken);
    }

    public Task<ReiOperationInfo> StartBuildAsync(ReiBuildOptions options, CancellationToken cancellationToken)
    {
        return _dispatcher.InvokeAsync(() => GetRequiredSession().StartBuild(options), cancellationToken);
    }

    public Task<ReiOperationInfo> StartPlaymodeAsync(CancellationToken cancellationToken)
    {
        return _dispatcher.InvokeAsync(() => GetRequiredSession().StartPlaymode(), cancellationToken);
    }

    public Task<ReiOperationInfo> StopPlaymodeAsync(CancellationToken cancellationToken)
    {
        return _dispatcher.InvokeAsync(() => GetRequiredSession().StopPlaymode(), cancellationToken);
    }

    public Task<ReiOperationInfo> GetOperationAsync(string operationId, CancellationToken cancellationToken)
    {
        return _dispatcher.InvokeAsync(() => GetRequiredSession().GetOperation(operationId), cancellationToken);
    }

    public Task<ReiOperationInfo> CancelOperationAsync(string operationId, CancellationToken cancellationToken)
    {
        return _dispatcher.InvokeAsync(() => GetRequiredSession().CancelOperation(operationId), cancellationToken);
    }

    public Task<ReiLogList> GetLogsAsync(string? operationId, string minimumLevel, int limit, CancellationToken cancellationToken)
    {
        return _dispatcher.InvokeAsync(() => GetRequiredSession().GetLogs(operationId, minimumLevel, limit), cancellationToken);
    }

    public Task<ReiFrameCapture> CaptureFrameAsync(CancellationToken cancellationToken)
    {
        return _dispatcher.InvokeTaskAsync(() => GetRequiredSession().CaptureFrameAsync(cancellationToken), cancellationToken);
    }

    private IMcpEditorSession GetRequiredSession()
    {
        if (_sessionAccessor.TryGetSession(out var session)) return session!;

        throw new ReiMcpOperationException("editor_unavailable", "No project editor session is active. Open a Rei project and wait until it finishes loading.");
    }
}
