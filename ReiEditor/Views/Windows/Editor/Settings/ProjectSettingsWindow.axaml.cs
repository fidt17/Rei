using Avalonia;
using Avalonia.Controls;
using Avalonia.Input;
using Avalonia.Interactivity;
using ReiEditor.ViewModels.Windows.Editor.Settings;

namespace ReiEditor.Views.Windows.Editor.Settings;

public partial class ProjectSettingsWindow : Window
{
    public ProjectSettingsWindow()
    {
        InitializeComponent();
    }

    private void OnSettingsLayoutSizeChanged(object? sender, SizeChangedEventArgs e)
    {
        if (sender is Grid layout)
            PhysicsPage.Width = System.Math.Max(0, e.NewSize.Width - layout.ColumnDefinitions[0].ActualWidth);
    }

    private void OnCollisionLayoutSizeChanged(object? sender, SizeChangedEventArgs e)
    {
        var sideBySide = e.NewSize.Width >= 835;
        CollisionLayout.ColumnDefinitions[1].Width = new GridLength(sideBySide ? 420 : 0);
        Grid.SetRow(UserLayersPanel, sideBySide ? 0 : 1);
        Grid.SetColumn(UserLayersPanel, sideBySide ? 1 : 0);
        UserLayersPanel.Margin = sideBySide ? new Thickness(14, 0, 0, 0) : new Thickness(0, 16, 0, 0);
    }

    private void OnLayerNameLostFocus(object? sender, RoutedEventArgs e) => Rename(sender);

    private void OnLayerNameKeyDown(object? sender, KeyEventArgs e)
    {
        if (e.Key != Key.Enter) return;
        Rename(sender);
        e.Handled = true;
    }

    private void Rename(object? sender)
    {
        if (sender is TextBox {DataContext: CollisionLayersViewModel.Slot {CanRename: true} slot} textBox &&
            DataContext is ProjectPhysicsSettingsViewModel {Layers: {} layers})
            textBox.SetCurrentValue(TextBox.TextProperty, layers.Rename(slot, textBox.Text ?? ""));
    }

    private void OnPairClick(object? sender, RoutedEventArgs e)
    {
        if (sender is CheckBox {DataContext: CollisionLayersViewModel.Cell cell, IsChecked: bool enabled})
            cell.Change(enabled);
    }
}
