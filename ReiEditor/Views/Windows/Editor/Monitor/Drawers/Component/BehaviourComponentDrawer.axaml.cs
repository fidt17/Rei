using System;
using System.Linq;
using Avalonia;
using Avalonia.Controls;
using ReiEditor.ViewModels.Windows.Editor.Monitor.Drawers.Components;
using ReiEditor.Views.DesignSystem.Controls;
using Avalonia.Markup.Xaml;

namespace ReiEditor.Views.Windows.Editor.Monitor.Drawers.Component;

public partial class BehaviourComponentDrawer : UserControl
{
    private readonly Button _options;
    private readonly MenuFlyout _menu;

    public BehaviourComponentDrawer()
    {
        InitializeComponent();
        _options = this.GetControl<Button>("ComponentOptions");
        _menu = new ReiMenuFlyout(() => (DataContext as BehaviourComponentDrawerViewModel)?.ContextMenu?.Options,
            PlacementMode.BottomEdgeAlignedRight);
        _options.Flyout = _menu;
        PopulateMenu();
    }

    protected override void OnDataContextChanged(EventArgs e)
    {
        base.OnDataContextChanged(e);
        if (_options is not null) PopulateMenu();
    }

    protected override void OnAttachedToVisualTree(VisualTreeAttachmentEventArgs e)
    {
        base.OnAttachedToVisualTree(e);
        PopulateMenu();
    }

    private void PopulateMenu()
    {
        _menu.Hide();
        _menu.Items.Clear();
        var options = (DataContext as BehaviourComponentDrawerViewModel)?.ContextMenu?.Options;
        _options.IsVisible = options?.Any(option => !option.IsSeparator) == true;
    }

    private void InitializeComponent()
    {
        AvaloniaXamlLoader.Load(this);
    }
}
