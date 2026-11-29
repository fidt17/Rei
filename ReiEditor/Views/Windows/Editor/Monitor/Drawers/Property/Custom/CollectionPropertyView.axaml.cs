using System;
using System.Linq;
using Avalonia;
using Avalonia.Controls;
using Avalonia.Controls.Primitives;
using Avalonia.Input;
using Avalonia.Threading;
using Avalonia.VisualTree;
using ReiEditor.ViewModels.Windows.Editor.Monitor.Drawers.Property.Custom.Collection;

namespace ReiEditor.Views.Windows.Editor.Monitor.Drawers.Property.Custom;

public partial class CollectionPropertyView : UserControl
{
    private Grid? _markedRow;

    public CollectionPropertyView()
    {
        InitializeComponent();
    }

    protected override void OnDetachedFromVisualTree(VisualTreeAttachmentEventArgs e)
    {
        Mark(null, false);
        base.OnDetachedFromVisualTree(e);
    }

    private void PreviewMove(object? sender, VectorEventArgs e)
    {
        if (sender is not Thumb { DataContext: CollectionItemViewModel item } handle ||
            DataContext is not CollectionPropertyViewModel vm) return;
        var from = vm.Value.IndexOf(item);
        var to = FindDestination(handle, from, e.Vector.Y, vm.Value.Count);
        Mark(to == from ? null : RowAt(to), to > from);
    }

    private void FinishMove(object? sender, VectorEventArgs e)
    {
        Mark(null, false);
        if (sender is not Thumb { DataContext: CollectionItemViewModel item } handle ||
            DataContext is not CollectionPropertyViewModel vm) return;
        var from = vm.Value.IndexOf(item);
        vm.MoveItem(item, FindDestination(handle, from, e.Vector.Y, vm.Value.Count));
    }

    private void MoveWithKeys(object? sender, KeyEventArgs e)
    {
        if (sender is not Thumb { DataContext: CollectionItemViewModel item } ||
            DataContext is not CollectionPropertyViewModel vm || e.Key is not (Key.Up or Key.Down)) return;
        var from = vm.Value.IndexOf(item);
        if (from < 0) return;
        var to = from + (e.Key == Key.Up ? -1 : 1);
        if (vm.MoveItem(item, to))
            Dispatcher.UIThread.Post(() => RowAt(to)?.Children.OfType<Thumb>().FirstOrDefault()?.Focus(NavigationMethod.Tab), DispatcherPriority.Loaded);
        e.Handled = true;
    }

    private int FindDestination(Thumb handle, int from, double travel, int count)
    {
        if (from < 0 || handle.TranslatePoint(new Point(0, handle.Bounds.Height / 2), CollectionRows) is not { } start) return from;
        var target = start.Y + travel;
        var nearest = Math.Abs(travel);
        var destination = from;
        for (var index = 0; index < count; index++)
        {
            var row = RowAt(index);
            if (row?.TranslatePoint(new Point(0, row.Bounds.Height / 2), CollectionRows) is not { } center) continue;
            var distance = Math.Abs(center.Y - target);
            if (distance >= nearest) continue;
            nearest = distance;
            destination = index;
        }
        return destination;
    }

    private Grid? RowAt(int index) => CollectionRows.ContainerFromIndex(index)?.GetVisualDescendants().OfType<Grid>()
        .FirstOrDefault(grid => grid.Classes.Contains("rei-collection-row"));

    private void Mark(Grid? row, bool after)
    {
        _markedRow?.Classes.Remove("drop-before");
        _markedRow?.Classes.Remove("drop-after");
        _markedRow = row;
        row?.Classes.Add(after ? "drop-after" : "drop-before");
    }
}
