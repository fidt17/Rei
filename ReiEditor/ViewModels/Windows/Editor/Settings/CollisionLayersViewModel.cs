using System;
using System.Collections.Generic;
using System.Linq;
using Avalonia.Threading;
using ReiEditor.Models.Services.Assets.DataAssets;
using ReiEditor.Models.Services.Components;
using ReiEditor.ViewModels.Common;

namespace ReiEditor.ViewModels.Windows.Editor.Settings;

public sealed class CollisionLayersViewModel : BaseViewModel
{
    public sealed record Slot(int Id, string Name, bool CanRename);
    public sealed record Cell(string Pair, bool Enabled, Action<bool> Change);
    public sealed record Row(Slot Layer, Cell[] Cells);

    private Slot[] _slots = [];
    public Slot[] UserSlots { get => _slots; private set => SetField(ref _slots, value); }

    private Slot[] _columns = [];
    public Slot[] Columns { get => _columns; private set => SetField(ref _columns, value); }

    private Row[] _rows = [];
    public Row[] Rows { get => _rows; private set => SetField(ref _rows, value); }

    private readonly SerializedProperty _property;
    private readonly Action<string> _commit;
    private bool _disposed;

    public CollisionLayersViewModel(SerializedProperty property, Action<string> commit)
    {
        _property = property;
        _commit = commit;
        property.ValueChangedEvent += HandleChange;
        Refresh();
    }

    public string Rename(Slot slot, string name)
    {
        var rules = Read();
        if (!_disposed && rules.SetName(slot.Id, name)) _commit(rules.Write());
        return Read().AllLayers.FirstOrDefault(layer => layer.Id == slot.Id)?.Name ?? "";
    }

    public override void Dispose()
    {
        _disposed = true;
        _property.ValueChangedEvent -= HandleChange;
        base.Dispose();
    }

    private CollisionLayerRules Read() => CollisionLayerRules.Read(_property.Value) ?? new();

    private void HandleChange(object? _) => Dispatcher.UIThread.Post(Refresh);

    private void Refresh()
    {
        if (_disposed) return;
        var rules = Read();
        var names = rules.AllLayers.ToDictionary(layer => layer.Id, layer => layer.Name);
        var slots = Enumerable.Range(0, CollisionLayerRules.SLOT_COUNT)
            .Select(id => new Slot(id, names.GetValueOrDefault(id, ""), id >= CollisionLayerRules.FIRST_USER_LAYER)).ToArray();
        var userSlots = slots.Where(slot => slot.CanRename).ToArray();
        if (!UserSlots.SequenceEqual(userSlots)) UserSlots = userSlots;

        var named = slots.Where(slot => slot.Name.Length > 0).ToArray();
        var columns = named.Reverse().ToArray();
        if (!Columns.SequenceEqual(columns)) Columns = columns;
        Rows = named.Select((row, index) => new Row(row, columns.Take(columns.Length - index).Select(column =>
            new Cell($"{row.Name} / {column.Name}", rules.IsEnabled(row.Id, column.Id), enabled =>
            {
                if (_disposed) return;
                var updated = Read();
                updated.SetEnabled(row.Id, column.Id, enabled);
                _commit(updated.Write());
            })).ToArray())).ToArray();
    }
}
