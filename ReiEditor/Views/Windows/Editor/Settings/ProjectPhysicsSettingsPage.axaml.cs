using Avalonia.Controls;
using Avalonia.Input;
using Avalonia.Interactivity;
using ReiEditor.ViewModels.Windows.Editor.Settings;

namespace ReiEditor.Views.Windows.Editor.Settings;

public partial class ProjectPhysicsSettingsPage : UserControl
{
    public ProjectPhysicsSettingsPage() => InitializeComponent();

    private void OnLayerNameLostFocus(object? sender, RoutedEventArgs e) => Rename(sender);

    private void OnLayerNameKeyDown(object? sender, KeyEventArgs e)
    {
        if (e.Key != Key.Enter) return;
        Rename(sender);
        e.Handled = true;
    }

    private void Rename(object? sender)
    {
        if (sender is TextBox { DataContext: CollisionLayersViewModel.Slot { CanRename: true } slot } textBox &&
            DataContext is ProjectPhysicsSettingsViewModel { Layers: { } layers })
            textBox.SetCurrentValue(TextBox.TextProperty, layers.Rename(slot, textBox.Text ?? ""));
    }

    private void OnPairClick(object? sender, RoutedEventArgs e)
    {
        if (sender is CheckBox { DataContext: CollisionLayersViewModel.Cell cell, IsChecked: bool enabled })
            cell.Change(enabled);
    }
}
