using Avalonia.Controls;
using Avalonia.Input;
using ReiEditor.ViewModels.Windows.Editor;

namespace ReiEditor.Views.Windows.Editor;

public partial class ProjectEditorWindow : Window
{
	public ProjectEditorWindow()
	{
		InitializeComponent();
	}

    protected override void OnKeyDown(KeyEventArgs e)
    {
        base.OnKeyDown(e);
        if (e.Handled || e.KeyModifiers != KeyModifiers.Control) return;
        if (DataContext is not ProjectEditorWindowViewModel { InteractionOverlay.CanInteract: true } viewModel) return;

        var command = e.Key switch
        {
            Key.B => (System.Windows.Input.ICommand)viewModel.BuildProjectCommand,
            Key.I => viewModel.ImportEngineResourcesCommand,
            _ => null
        };
        if (command?.CanExecute(null) != true) return;

        command.Execute(null);
        e.Handled = true;
    }
}
