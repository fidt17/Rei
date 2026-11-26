using System;
using System.Windows.Input;
using ReiEditor.Models.EditorApp.MainWindow;
using ReiEditor.Models.EditorApp.Project.Commands.Assets;
using ReiEditor.Models.Services.Assets.DataAssets;
using ReiEditor.ViewModels.Windows.Editor.Settings;
using ReiEditor.Views.Windows.Editor.Settings;

namespace ReiEditor.ViewModels.Windows.Editor.Commands;

public sealed class OpenProjectSettingsCommand(IMainWindowService mainWindow, IDataAssetService assets, SetDataAssetPropertyCommand setProperty) : ICommand
{
    public event EventHandler? CanExecuteChanged;
    private ProjectSettingsWindow? _window;

    public bool CanExecute(object? parameter) => _window == null;

    public void Execute(object? parameter)
    {
        if (!CanExecute(parameter)) return;
        var viewModel = new ProjectPhysicsSettingsViewModel(assets, setProperty);
        _window = new ProjectSettingsWindow { DataContext = viewModel };
        _window.Closed += (_, _) =>
        {
            _window = null;
            viewModel.Dispose();
            CanExecuteChanged?.Invoke(this, EventArgs.Empty);
        };
        CanExecuteChanged?.Invoke(this, EventArgs.Empty);
        mainWindow.ShowDialog(_window);
        _ = viewModel.Load();
    }
}
