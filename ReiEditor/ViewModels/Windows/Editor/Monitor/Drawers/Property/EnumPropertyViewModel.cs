using System;
using System.Collections.ObjectModel;
using System.ComponentModel;
using System.Linq;
using ReiEditor.Models.Services.Assets.Scripting.Serialization;
using ReiEditor.Models.Services.Components;

namespace ReiEditor.ViewModels.Windows.Editor.Monitor.Drawers.Property;

public class EnumPropertyViewModel : BasePropertyViewModel<int>
{
    public ObservableCollection<string> Options { get; } = new();
    
    #region SelectedValue

    private string _selectedValue = "";
    public string SelectedValue
    {
        get => _selectedValue;
        set
        {
            if (_updatingSelection || !Options.Contains(value) || !_serializableEnum.Options.TryGetValue(value, out var option)) return;
            if (!SetField(ref _selectedValue, value)) return;
            Value = option;
            SyncSelectedValue();
        }
    }

    #endregion

    private readonly SerializableEnum _serializableEnum;

    private bool _updatingSelection;
    
#pragma warning disable CS8618 // Non-nullable field must contain a non-null value when exiting constructor. Consider declaring as nullable.
    public EnumPropertyViewModel() { }
#pragma warning restore CS8618 // Non-nullable field must contain a non-null value when exiting constructor. Consider declaring as nullable.

    public EnumPropertyViewModel(SerializedProperty property, ISerializableObjectsRegistry serializableObjectsRegistry,
        Action<object>? commit = null, string? excludedOption = null) : base(property, commit)
    {
        _serializableEnum = serializableObjectsRegistry.GetEnum(property.SourceType.Split("::").Last())!;
        if (_serializableEnum == null) throw new Exception($"Could not find serializable enum data for type: {property.SourceType}");
        
        foreach (var option in _serializableEnum.Options.Keys)
        {
            if (option != excludedOption) Options.Add(option);
        }

        var initialOption = _serializableEnum.Options.First(x => x.Value == Value).Key;
        UpdateSelectedValue(Options.Contains(initialOption) ? initialOption : "");
        PropertyChanged += HandlePropertyChanged;
    }

    public override void Dispose()
    {
        PropertyChanged -= HandlePropertyChanged;
        base.Dispose();
    }

    protected override int ParseValue(object? value)
    {
        if (value is long l)
        {
            return (int) l;
        }

        if (value is int i)
        {
            return i;
        }
        
        throw new Exception($"Not supported value type: {value}");
    }

    private void HandlePropertyChanged(object? sender, PropertyChangedEventArgs args)
    {
        if (args.PropertyName == nameof(Value)) SyncSelectedValue();
    }

    private void SyncSelectedValue()
    {
        if (_serializableEnum.Options.TryGetValue(_selectedValue, out var selectedValue) && selectedValue == Value) return;

        var matchingOption = Options.FirstOrDefault(option => _serializableEnum.Options[option] == Value);
        if (matchingOption != null) UpdateSelectedValue(matchingOption);
        else if (_serializableEnum.Options.ContainsValue(Value)) UpdateSelectedValue("");
    }

    private void UpdateSelectedValue(string selectedValue)
    {
        _updatingSelection = true;
        try { SetField(ref _selectedValue, selectedValue, nameof(SelectedValue)); }
        finally { _updatingSelection = false; }
    }
}
