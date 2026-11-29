using System;
using System.Linq;
using Avalonia;
using Avalonia.Controls;
using Avalonia.Layout;
using Avalonia.Media;
using Avalonia.Styling;
using ReiEditor.ViewModels.Controls;
using ReiEditor.ViewModels.Windows.Editor.Monitor.Drawers.Components;
using ReiEditor.Views.DesignSystem.Controls;
using Avalonia.Markup.Xaml;

namespace ReiEditor.Views.Windows.Editor.Monitor.Drawers.Component;

public partial class BehaviourComponentDrawer : UserControl
{
    private readonly Button _options;
    private readonly MenuFlyout _menu = new() { Placement = PlacementMode.BottomEdgeAlignedRight, VerticalOffset = 4 };

    public BehaviourComponentDrawer()
    {
        InitializeComponent();
        _options = this.GetControl<Button>("ComponentOptions");
        _options.Flyout = _menu;
        _menu.Opening += (_, _) => RefreshMenuState();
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
        if (!_options.IsVisible || options is null) return;

        _menu.FlyoutPresenterTheme = FindTheme("Rei.Menu.Inset");

        foreach (var option in options)
        {
            if (option.IsSeparator || (option.IsDestructive && _menu.Items.Count > 0))
                _menu.Items.Add(new Separator { Theme = FindTheme("Rei.Menu.Divider") });
            if (option.IsSeparator) continue;

            var item = new MenuItem { DataContext = option, Header = option.Text, Command = option.Command, Theme = FindTheme("Rei.Menu.Item") };
            item.Classes.Set("destructive", option.IsDestructive);
            if (option.IconKey is { } iconKey && this.TryFindResource(iconKey, out var resource) && resource is Geometry geometry)
                item.Icon = new PathIcon { Data = geometry, Width = 14, Height = 14, VerticalAlignment = VerticalAlignment.Center };
            _menu.Items.Add(item);
        }
    }

    private void RefreshMenuState()
    {
        foreach (var item in _menu.Items.OfType<MenuItem>())
        {
            if (item.DataContext is not ContextMenuOption option) continue;
            option.Command.InvokeCanExecuteChanged();
            var tip = option.ToolTip;
            item.Classes.Set("rei-tooltip-target", tip is not null);
            ToolTip.SetTip(item, tip is null ? null : new ReiToolTip { Content = tip });
        }
    }

    private ControlTheme? FindTheme(string key) =>
        this.TryFindResource(key, out var resource) ? resource as ControlTheme : null;

    private void InitializeComponent()
    {
        AvaloniaXamlLoader.Load(this);
    }
}
