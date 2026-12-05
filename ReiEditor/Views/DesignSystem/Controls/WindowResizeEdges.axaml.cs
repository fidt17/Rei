using Avalonia;
using Avalonia.Controls;
using Avalonia.Input;
using Avalonia.VisualTree;

namespace ReiEditor.Views.DesignSystem.Controls;

public sealed partial class WindowResizeEdges : UserControl
{
    private Window? _window;

    public WindowResizeEdges() => InitializeComponent();

    protected override void OnAttachedToVisualTree(VisualTreeAttachmentEventArgs e)
    {
        base.OnAttachedToVisualTree(e);
        _window = e.Root as Window;
        if (_window == null) return;
        _window.PropertyChanged += HandleWindowChanged;
        UpdateVisibility();
    }

    protected override void OnDetachedFromVisualTree(VisualTreeAttachmentEventArgs e)
    {
        if (_window != null) _window.PropertyChanged -= HandleWindowChanged;
        _window = null;
        base.OnDetachedFromVisualTree(e);
    }

    private void HandleWindowChanged(object? sender, AvaloniaPropertyChangedEventArgs e)
    {
        if (e.Property == Window.WindowStateProperty || e.Property == Window.CanResizeProperty)
            UpdateVisibility();
    }

    private void UpdateVisibility() => IsVisible = _window is { CanResize: true, WindowState: WindowState.Normal };

    private void OnResizeEdgePressed(object? sender, PointerPressedEventArgs e)
    {
        if (_window is not { } window || e.Source is not Border { Tag: WindowEdge edge } ||
            !e.GetCurrentPoint(window).Properties.IsLeftButtonPressed) return;
        window.BeginResizeDrag(edge, e);
        e.Handled = true;
    }
}
