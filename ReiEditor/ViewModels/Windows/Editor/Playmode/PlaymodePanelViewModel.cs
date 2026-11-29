using System;
using Avalonia.Threading;
using ReiEditor.Models.Services.Engine.Api;
using ReiEditor.Models.Services.Engine.Playmode;
using ReiEditor.Models.Services.Windows.Playmode;
using ReiEditor.Utils.Factory;
using ReiEditor.ViewModels.Common;
using ReiEditor.ViewModels.Windows.Editor.Playmode.Commands;

namespace ReiEditor.ViewModels.Windows.Editor.Playmode;

public class PlaymodePanelViewModel : BaseViewModel
{
    public StartPlaymodeCommand StartPlaymodeCommand { get; }
    public StopPlaymodeCommand StopPlaymodeCommand { get; }

    #region WindowProvider

    private EngineWindowProviderViewModel? _windowProvider;
    public EngineWindowProviderViewModel? WindowProvider
    {
        get => _windowProvider;
        private set => SetField(ref _windowProvider, value);
    }

    #endregion

    #region PlayModeActive

    private bool _playModeActive;
    public bool PlayModeActive
    {
        get => _playModeActive;
        private set => SetField(ref _playModeActive, value);
    }

    #endregion

    #region EditorModeActive

    private bool _editorModeActive;
    public bool EditorModeActive
    {
        get => _editorModeActive;
        private set => SetField(ref _editorModeActive, value);
    }

    #endregion

    #region EngineActive

    private bool _engineActive;
    public bool EngineActive
    {
        get => _engineActive;
        private set => SetField(ref _engineActive, value);
    }

    #endregion

    private bool _engineStarting;
    public bool EngineStarting
    {
        get => _engineStarting;
        private set => SetField(ref _engineStarting, value);
    }

    #region RenderModeSelection

    private RenderModeSelectionViewModel _renderModeSelection = new();
    public RenderModeSelectionViewModel RenderModeSelection
    {
        get => _renderModeSelection;
        private set => SetField(ref _renderModeSelection, value);
    }

    #endregion

    #region EditorGridOptions

    private EditorGridOptionsViewModel _editorGridOptions = new();
    public EditorGridOptionsViewModel EditorGridOptions
    {
        get => _editorGridOptions;
        private set => SetField(ref _editorGridOptions, value);
    }

    #endregion

    #region UIRenderOptions

    private UIRenderOptionsViewModel _uiRenderOptions = new();
    public UIRenderOptionsViewModel UIRenderOptions
    {
        get => _uiRenderOptions;
        private set => SetField(ref _uiRenderOptions, value);
    }

    #endregion

    #region TransformationSpaceSettings

    private TransformationControlSettingsViewModel _transformationControlSettings = new();
    public TransformationControlSettingsViewModel TransformationControlSettings
    {
        get => _transformationControlSettings;
        private set => SetField(ref _transformationControlSettings, value);
    }

    #endregion

    private readonly IEngineRunner _engineRunner;
    private readonly IEngineWindowController _engineWindow;
    private readonly IEngineApi _engineApi;

#pragma warning disable CS8618
    public PlaymodePanelViewModel()
    {
        _windowProvider = null;
    }
#pragma warning restore CS8618

    public PlaymodePanelViewModel(
        IFactory<StartPlaymodeCommand> startPlaymodeCommand,
        IFactory<StopPlaymodeCommand> stopPlaymodeCommand,
        IEngineWindowController engineWindow,
        IFactory<RenderModeSelectionViewModel> renderModeSelection,
        IFactory<EditorGridOptionsViewModel> editorGridOptions,
        IFactory<UIRenderOptionsViewModel> uiRenderOptions,
        IFactory<TransformationControlSettingsViewModel> transformationSpaceSettings,
        IEngineApi engineApi,
        IEngineRunner engineRunner)
    {
        _windowProvider = null;
        _engineWindow = engineWindow;
        _engineApi = engineApi;
        _engineRunner = engineRunner;

        RenderModeSelection = renderModeSelection.CreateInstance();
        EditorGridOptions = editorGridOptions.CreateInstance();
        UIRenderOptions = uiRenderOptions.CreateInstance();
        TransformationControlSettings = transformationSpaceSettings.CreateInstance();

        StartPlaymodeCommand = startPlaymodeCommand.CreateInstance();
        StopPlaymodeCommand = stopPlaymodeCommand.CreateInstance();

        _engineRunner.IsPlaymodeActive.Subscribe(HandlePlaymodeActiveValueChangedEvent);
        _engineRunner.IsEditorActive.Subscribe(HandleIsEditorActiveValueChangedEvent);
        _engineRunner.IsActive.Subscribe(HandleIsEngineActiveValueChangedEvent);
        _engineRunner.IsEngineStarting.Subscribe(HandleEngineStartingChanged);
        _engineWindow.WindowPointer.Subscribe(HandleWindowPointerChangedEvent);
    }

    public override void Dispose()
    {
        base.Dispose();

        _engineRunner.IsPlaymodeActive.Unsubscribe(HandlePlaymodeActiveValueChangedEvent);
        _engineRunner.IsEditorActive.Unsubscribe(HandleIsEditorActiveValueChangedEvent);
        _engineRunner.IsActive.Unsubscribe(HandleIsEngineActiveValueChangedEvent);
        _engineRunner.IsEngineStarting.Unsubscribe(HandleEngineStartingChanged);
        _engineWindow.WindowPointer.Unsubscribe(HandleWindowPointerChangedEvent);

        RenderModeSelection.Dispose();
        EditorGridOptions.Dispose();
        UIRenderOptions.Dispose();
        TransformationControlSettings.Dispose();

        StartPlaymodeCommand.Dispose();
        StopPlaymodeCommand.Dispose();
    }

    private void HandleWindowPointerChangedEvent(IntPtr? ptr)
    {
        Dispatcher.UIThread.InvokeAsync(() =>
        {
            // Native window is created before scene loading ends. Attach it only after readiness.
            ptr = _engineWindow.WindowPointer.Value;
            if (ptr == null || !_engineRunner.IsActive.Value)
            {
                WindowProvider = null;
            }
            else
            {
                WindowProvider = new EngineWindowProviderViewModel(ptr.Value, _engineApi, _engineWindow);
            }
        });
    }

    private void HandlePlaymodeActiveValueChangedEvent(bool isActive)
    {
        PlayModeActive = isActive;
    }

    private void HandleIsEditorActiveValueChangedEvent(bool isActive)
    {
        EditorModeActive = isActive;
    }

    private void HandleEngineStartingChanged(bool isStarting) => EngineStarting = isStarting;

    private void HandleIsEngineActiveValueChangedEvent(bool isActive)
    {
        EngineActive = isActive;
        HandleWindowPointerChangedEvent(_engineWindow.WindowPointer.Value);
    }
}
