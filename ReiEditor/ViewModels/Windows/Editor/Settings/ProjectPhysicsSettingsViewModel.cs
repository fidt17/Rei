using System;
using System.Collections.Generic;
using System.Linq;
using System.Threading.Tasks;
using Avalonia.Threading;
using ReactiveUI;
using ReiEditor.Models.EditorApp.Project.Commands.Assets;
using ReiEditor.Models.Services.Assets;
using ReiEditor.Models.Services.Assets.DataAssets;
using ReiEditor.Models.Services.Assets.Scripting.Serialization.Types;
using ReiEditor.Models.Services.Components;
using ReiEditor.ViewModels.Common;

namespace ReiEditor.ViewModels.Windows.Editor.Settings;

public sealed class ProjectPhysicsSettingsViewModel(IDataAssetService assets, SetDataAssetPropertyCommand setProperty) : BaseViewModel
{
    public sealed class NumberSetting(string name, SerializedProperty property, decimal minimum, decimal maximum,
        decimal increment, Action<SerializedProperty, object> commit) : BaseViewModel
    {
        public string Name { get; } = name;
        public decimal Minimum { get; } = minimum;
        public decimal Maximum { get; } = maximum;
        public decimal Increment { get; } = increment;
        public string Format => property.Type == SerializedTypeEnum.Integer ? "0" : "0.##";
        public decimal? Value
        {
            get => Convert.ToDecimal(property.Value);
            set
            {
                if (value is not { } number || number < Minimum || number > Maximum || Value == number) return;
                object serialized = property.Type == SerializedTypeEnum.Integer ? (object)decimal.ToInt32(number) : (float)number;
                commit(property, serialized);
            }
        }

        public void NotifyValueChanged() => this.RaisePropertyChanged(nameof(Value));
    }

    private NumberSetting[] _gravity = [];
    public NumberSetting[] Gravity { get => _gravity; private set => SetField(ref _gravity, value); }

    private NumberSetting[] _simulation = [];
    public NumberSetting[] Simulation { get => _simulation; private set => SetField(ref _simulation, value); }

    private CollisionLayersViewModel? _layers;
    public CollisionLayersViewModel? Layers { get => _layers; private set => SetField(ref _layers, value); }

    private string _status = "Loading physics settings…";
    public string Status { get => _status; private set => SetField(ref _status, value); }

    private readonly List<(SerializedProperty Property, Action<object?> Handler)> _subscriptions = new();
    private DataAsset? _asset;
    private bool _disposed;

    public async Task Load()
    {
        try
        {
            var asset = await assets.Load(SpecialAssetIds.PHYSICS_SETTINGS);
            if (_disposed) return;
            if (asset == null)
            {
                Status = "Physics settings asset could not be loaded.";
                return;
            }
            _asset = asset;
            Gravity = new[] {"X", "Y", "Z"}.Select(axis => Number("_gravity" + axis, axis, -10000, 10000, 0.1m)).ToArray();
            Simulation =
            [
                Number("_stepsPerSecond", "Steps per second", 1, 1000, 1),
                Number("_maxStepsPerFrame", "Max steps per frame", 1, 128, 1),
                Number("_maxBodies", "Max bodies", 1, 1048576, 1)
            ];
            var rules = asset.GetProperty(CollisionLayerRules.PROPERTY);
            Layers = new CollisionLayersViewModel(rules, value => Commit(rules, value));
            Status = "Changes apply the next time you enter Play.";
        }
        catch (Exception ex)
        {
            if (!_disposed) Status = $"Failed to load physics settings. {ex.Message}";
        }
    }

    public override void Dispose()
    {
        _disposed = true;
        foreach (var (property, handler) in _subscriptions) property.ValueChangedEvent -= handler;
        _subscriptions.Clear();
        Layers?.Dispose();
        base.Dispose();
    }

    private NumberSetting Number(string key, string name, decimal minimum, decimal maximum, decimal increment)
    {
        var property = _asset!.GetProperty(key);
        var setting = new NumberSetting(name, property, minimum, maximum, increment, Commit);
        Action<object?> notify = _ => Dispatcher.UIThread.Post(setting.NotifyValueChanged);
        property.ValueChangedEvent += notify;
        _subscriptions.Add((property, notify));
        return setting;
    }

    private async void Commit(SerializedProperty property, object value)
    {
        if (_disposed || _asset == null) return;
        try
        {
            var result = await setProperty.SetAsync(_asset, property, value);
            if (!_disposed && result == null) Status = "Could not apply the change.";
        }
        catch (Exception ex)
        {
            if (!_disposed) Status = $"Failed to edit physics settings. {ex.Message}";
        }
    }
}
