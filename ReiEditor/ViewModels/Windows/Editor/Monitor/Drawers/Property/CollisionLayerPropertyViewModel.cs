using System;
using System.ComponentModel;
using System.Linq;
using System.Threading.Tasks;
using Avalonia.Threading;
using ReactiveUI;
using ReiEditor.Models.Services.Assets;
using ReiEditor.Models.Services.Assets.DataAssets;
using ReiEditor.Models.Services.Components;

namespace ReiEditor.ViewModels.Windows.Editor.Monitor.Drawers.Property;

public sealed class CollisionLayerPropertyViewModel : BasePropertyViewModel<int>
{
    public sealed record Option(int Id, string Name);

    private Option[] _options = Array.Empty<Option>();
    public Option[] Options { get => _options; private set => SetField(ref _options, value); }
    public Option? Selected
    {
        get => Options.FirstOrDefault(option => option.Id == Value) ?? Options.FirstOrDefault();
        set { if (value != null && value != Selected) Value = value.Id; }
    }

    private SerializedProperty? _rules;
    private bool _disposed;

    public CollisionLayerPropertyViewModel(SerializedProperty property, IDataAssetService assets, Action<object> commit)
        : base(property, commit)
    {
        PropertyChanged += OnPropertyChanged;
        RefreshOptions();
        _ = Load(assets);
    }

    public override void Dispose()
    {
        _disposed = true;
        PropertyChanged -= OnPropertyChanged;
        if (_rules != null) _rules.ValueChangedEvent -= OnRulesChanged;
        base.Dispose();
    }

    protected override int ParseValue(object? value) => Convert.ToInt32(value);

    private async Task Load(IDataAssetService assets)
    {
        var asset = await assets.Load(SpecialAssetIds.PHYSICS_SETTINGS);
        await Dispatcher.UIThread.InvokeAsync(() =>
        {
            if (_disposed || asset == null || !asset.Properties.TryGetValue(CollisionLayerRules.PROPERTY, out _rules)) return;
            _rules.ValueChangedEvent += OnRulesChanged;
            RefreshOptions();
        });
    }

    private void OnRulesChanged(object? _) => Dispatcher.UIThread.Post(RefreshOptions);
    private void OnPropertyChanged(object? sender, PropertyChangedEventArgs args)
    {
        if (args.PropertyName == nameof(Value)) this.RaisePropertyChanged(nameof(Selected));
    }

    private void RefreshOptions()
    {
        if (_disposed) return;
        var rules = CollisionLayerRules.Read(_rules?.Value) ?? new();
        Options = rules.AllLayers.Select(layer => new Option(layer.Id, layer.Name)).ToArray();
        this.RaisePropertyChanged(nameof(Selected));
    }
}
