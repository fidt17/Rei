using Avalonia;
using Avalonia.Controls;

namespace ReiEditor.Views.DesignSystem.Controls;

public sealed class ReiToolTip : ToolTip
{
    public static readonly StyledProperty<string?> ShortcutProperty =
        AvaloniaProperty.Register<ReiToolTip, string?>(nameof(Shortcut));

    public string? Shortcut
    {
        get => GetValue(ShortcutProperty);
        set => SetValue(ShortcutProperty, value);
    }
}
