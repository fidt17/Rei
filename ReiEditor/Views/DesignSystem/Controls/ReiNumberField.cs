using Avalonia;
using Avalonia.Controls;

namespace ReiEditor.Views.DesignSystem.Controls;

public sealed class ReiNumberField : NumericUpDown
{
    public static readonly StyledProperty<string?> UnitProperty =
        AvaloniaProperty.Register<ReiNumberField, string?>(nameof(Unit));

    public string? Unit
    {
        get => GetValue(UnitProperty);
        set => SetValue(UnitProperty, value);
    }
}
