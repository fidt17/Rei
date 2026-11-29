using Avalonia;
using Avalonia.Automation;
using Avalonia.Controls;
using Avalonia.Input;
using Avalonia.Interactivity;
using Avalonia.Media;
using Avalonia.VisualTree;

namespace ReiEditor.Views.DesignSystem.Controls;

public sealed partial class WindowTitleBar : UserControl
{
    private static readonly Geometry MAXIMIZE_ICON = Geometry.Parse("M 2,2 H 10 V 10 H 2 Z");
    private static readonly Geometry RESTORE_ICON = Geometry.Parse("M 4,4 V 1 H 11 V 8 H 8 M 1,4 H 8 V 11 H 1 Z");

    public static readonly StyledProperty<object?> IdentityProperty =
        AvaloniaProperty.Register<WindowTitleBar, object?>(nameof(Identity));

    public static readonly StyledProperty<object?> ToolsProperty =
        AvaloniaProperty.Register<WindowTitleBar, object?>(nameof(Tools));

    private Window? _window;

    public object? Identity
    {
        get => GetValue(IdentityProperty);
        set => SetValue(IdentityProperty, value);
    }

    public object? Tools
    {
        get => GetValue(ToolsProperty);
        set => SetValue(ToolsProperty, value);
    }

    public WindowTitleBar()
    {
        Avalonia.Markup.Xaml.AvaloniaXamlLoader.Load(this);
        Label(this.GetControl<Button>("MinimizeButton"), "Minimize");
        Label(this.GetControl<Button>("MaximizeButton"), "Maximize");
        Label(this.GetControl<Button>("CloseButton"), "Close");
    }

    protected override void OnPropertyChanged(AvaloniaPropertyChangedEventArgs change)
    {
        base.OnPropertyChanged(change);

        if (change.Property == IdentityProperty) this.GetControl<ContentControl>("IdentityHost").Content = Identity;
        if (change.Property == ToolsProperty) this.GetControl<ContentControl>("ToolsHost").Content = Tools;
    }

    protected override void OnAttachedToVisualTree(VisualTreeAttachmentEventArgs e)
    {
        base.OnAttachedToVisualTree(e);
        _window = e.Root as Window;
        if (_window is null) return;

        _window.PropertyChanged += WindowChanged;
        UpdateWindowControls();
    }

    protected override void OnDetachedFromVisualTree(VisualTreeAttachmentEventArgs e)
    {
        if (_window is not null)
        {
            _window.PropertyChanged -= WindowChanged;
            _window = null;
        }

        base.OnDetachedFromVisualTree(e);
    }

    private void WindowChanged(object? sender, AvaloniaPropertyChangedEventArgs e)
    {
        if (e.Property == Window.WindowStateProperty || e.Property == Window.CanResizeProperty) UpdateWindowControls();
    }

    private void UpdateWindowControls()
    {
        if (_window is not { } window) return;

        var maximized = window.WindowState == WindowState.Maximized;
        this.GetControl<Avalonia.Controls.Shapes.Path>("MaximizeIcon").Data = maximized ? RESTORE_ICON : MAXIMIZE_ICON;
        this.GetControl<Button>("MaximizeButton").IsEnabled = window.CanResize;
        Label(this.GetControl<Button>("MaximizeButton"), maximized ? "Restore" : "Maximize");
    }

    private static void Label(Button button, string label)
    {
        AutomationProperties.SetName(button, label);
        if (ToolTip.GetTip(button) is ReiToolTip tip)
        {
            tip.Content = label;
            return;
        }

        button.Classes.Add("rei-tooltip-target");
        ToolTip.SetTip(button, new ReiToolTip { Content = label });
    }

    private void DragRegionPressed(object? sender, PointerPressedEventArgs e)
    {
        if (_window is not { } window || !e.GetCurrentPoint(this).Properties.IsLeftButtonPressed) return;

        if (e.ClickCount == 2) ChangeWindowSize();
        else window.BeginMoveDrag(e);

        e.Handled = true;
    }

    private void Minimize(object? sender, RoutedEventArgs e)
    {
        if (_window is { } window) window.WindowState = WindowState.Minimized;
    }

    private void ToggleMaximize(object? sender, RoutedEventArgs e) => ChangeWindowSize();

    private void ChangeWindowSize()
    {
        if (_window is not { CanResize: true } window) return;

        window.WindowState = window.WindowState == WindowState.Maximized ? WindowState.Normal : WindowState.Maximized;
    }

    private void Close(object? sender, RoutedEventArgs e) => _window?.Close();
}
