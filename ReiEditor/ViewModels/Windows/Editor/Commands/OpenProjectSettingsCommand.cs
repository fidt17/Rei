using System;
using System.Windows.Input;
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

    public event EventHandler? CanExecuteChanged;
    private ProjectSettingsWindow? _window;

    public bool CanExecute(object? parameter) => _window == null;

    public void Execute(object? parameter)
    {
        if (!CanExecute(parameter)) return;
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
            DataContext = dataAssetDrawerFactory.CreateInstance(new DefaultRenderingProfile()),
        });
        _window = window;
        window.Closed += (_, _) =>
        {
            _window = null;
            CanExecuteChanged?.Invoke(this, EventArgs.Empty);
        };
        CanExecuteChanged?.Invoke(this, EventArgs.Empty);
        window.SelectFirstSection();
        mainWindow.ShowDialog(window);
    }
}
