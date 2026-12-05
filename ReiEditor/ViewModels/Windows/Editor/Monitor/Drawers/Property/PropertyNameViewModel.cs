using ReiEditor.Models.Services.Components;
using ReiEditor.ViewModels.Common;

namespace ReiEditor.ViewModels.Windows.Editor.Monitor.Drawers.Property;

public class PropertyNameViewModel : BaseViewModel
{
    private string _value;
    public string Value
    {
        get => _value;
        internal set => SetField(ref _value, value);
    }

    public PropertyNameViewModel(SerializedProperty property)
    {
        _value = PropertyViewUtils.ConvertPropertyNameToEditorStyle(property.Name);
    }
}