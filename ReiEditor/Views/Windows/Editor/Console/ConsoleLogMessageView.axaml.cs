using Avalonia.Controls;
using Avalonia.Input;
using Avalonia.Interactivity;
using Avalonia.Markup.Xaml;
using Avalonia.VisualTree;
using ReiEditor.ViewModels.Windows.Editor.Console;

namespace ReiEditor.Views.Windows.Editor.Console;

public partial class ConsoleLogMessageView : UserControl
{
    public ConsoleLogMessageView()
    {
        AvaloniaXamlLoader.Load(this);
        AddHandler(PointerReleasedEvent, SelectLogOnTextRelease, RoutingStrategies.Tunnel);
    }

    private void SelectLogOnTextRelease(object? sender, PointerReleasedEventArgs e)
    {
        if (e.Source is not SelectableTextBlock || e.InitialPressMouseButton != MouseButton.Left) return;
        if (DataContext is ConsoleLogMessageViewModel log && this.FindAncestorOfType<ListBox>() is { } list)
            list.SetCurrentValue(ListBox.SelectedItemProperty, log);
    }
}
