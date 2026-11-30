using System;
using System.Collections.Generic;
using Avalonia.Controls;
using Avalonia.Controls.Primitives;
using Avalonia.Layout;
using Avalonia.Media;
using Avalonia.Styling;
using ReiEditor.ViewModels.Controls;

namespace ReiEditor.Views.DesignSystem.Controls;

internal sealed class ReiMenuFlyout : MenuFlyout
{
    private readonly Func<IEnumerable<ContextMenuOption>?> _options;

    public ReiMenuFlyout(Func<IEnumerable<ContextMenuOption>?> options, PlacementMode placement)
    {
        _options = options;
        Placement = placement;
        VerticalOffset = placement == PlacementMode.Pointer ? 0 : 4;
    }

    protected override bool ShowAtCore(Control placementTarget, bool showAtPointer = false)
    {
        if (IsOpen && ReferenceEquals(placementTarget, Target)) return false;
        FlyoutPresenterTheme = FindTheme(placementTarget, "Rei.Menu.Inset");
        Items.Clear();
        if (_options() is { } entries) AddOptions(placementTarget, Items, entries);
        return base.ShowAtCore(placementTarget, showAtPointer);
    }

    private static void AddOptions(Control owner, ItemCollection items, IEnumerable<ContextMenuOption> options)
    {
        foreach (var option in options)
        {
            if (option.IsSeparator || (option.IsDestructive && items.Count > 0 && items[^1] is not Separator))
                items.Add(new Separator { Theme = FindTheme(owner, "Rei.Menu.Divider") });
            if (option.IsSeparator) continue;

            option.Command.InvokeCanExecuteChanged();
            var item = new MenuItem { Header = option.Text, Theme = FindTheme(owner, "Rei.Menu.Item") };
            item.Classes.Set("destructive", option.IsDestructive);
            if (option.IconKey is { } key && owner.TryFindResource(key, out var resource) && resource is Geometry geometry)
                item.Icon = new PathIcon { Data = geometry, Width = 14, Height = 14, VerticalAlignment = VerticalAlignment.Center };
            if (option.ToolTip is { } tip)
            {
                item.Classes.Add("rei-tooltip-target");
                ToolTip.SetTip(item, new ReiToolTip { Content = tip });
            }
            if (option.NestedMenu is { } nested)
            {
                AddOptions(owner, item.Items, nested.Options);
                item.Classes.Set("has-submenu", item.Items.Count > 0);
            }
            else item.Command = option.Command;
            items.Add(item);
        }
    }

    private static ControlTheme? FindTheme(Control owner, string key) =>
        owner.TryFindResource(key, out var resource) ? resource as ControlTheme : null;
}
