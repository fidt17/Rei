using System;
using System.Windows.Input;
using Avalonia.Controls;
using ReiEditor.Models.EditorApp.MainWindow;
using ReiEditor.Models.EditorApp.Project.Commands.Assets;
using ReiEditor.Models.EditorApp.Selection;
using ReiEditor.Models.Services.Assets;
using ReiEditor.Models.Services.Assets.DataAssets;
using ReiEditor.Utils.Factory;
using ReiEditor.ViewModels.Windows.Editor.Monitor.Drawers;
using ReiEditor.ViewModels.Windows.Editor.Settings;
using ReiEditor.Views.Windows.Editor.Settings;

namespace ReiEditor.ViewModels.Windows.Editor.Commands;

public sealed class OpenProjectSettingsCommand(IMainWindowService mainWindow, IDataAssetService assets, SetDataAssetPropertyCommand setProperty,
    IFactory<DataAssetMonitorDrawerViewModel> dataAssetDrawerFactory) : ICommand
{
    private sealed class DefaultRenderingProfile : IAssetSelectable
    {
        public string AssetId => SpecialAssetIds.DEFAULT_RENDERER_SETTINGS;
        public string AssetName => "Renderer Settings";
        public string AssetPath => string.Empty;
        public bool IsAssetSupportedInMonitor => true;
        public void Select() { }
        public void Deselect() { }
    }

    public event EventHandler? CanExecuteChanged { add { } remove { } }
    private ProjectSettingsWindow? _window;

    public bool CanExecute(object? parameter) => true;

    public void Execute(object? parameter)
    {
        if (_window is { } open)
        {
            if (open.WindowState == WindowState.Minimized) open.WindowState = WindowState.Normal;
            open.Activate();
            return;
        }
        var window = new ProjectSettingsWindow();
        window.AddSection("Physics", "Rei.Icon.Build", () =>
        {
            var viewModel = new ProjectPhysicsSettingsViewModel(assets, setProperty);
            var page = new ProjectPhysicsSettingsPage { DataContext = viewModel };
            _ = viewModel.Load();
            return page;
        });
        window.AddSection("Rendering", "Rei.Icon.RenderSettings", () => new ProjectRenderingSettingsPage
        {
            DataContext = new ProjectRenderingSettingsViewModel(dataAssetDrawerFactory.CreateInstance(new DefaultRenderingProfile())),
        });
        _window = window;
        window.Closed += (_, _) => _window = null;
        window.SelectFirstSection();
        window.Show(mainWindow.GetMainWindow());
    }
}
