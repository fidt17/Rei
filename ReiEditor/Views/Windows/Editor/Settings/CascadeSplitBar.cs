using System;
using System.Collections.Generic;
using Avalonia;
using Avalonia.Controls;
using Avalonia.Input;
using Avalonia.Media;
using ReiEditor.ViewModels.Windows.Editor.Settings;

namespace ReiEditor.Views.Windows.Editor.Settings;

public sealed class CascadeSplitBar : Control
{
    private const double TRACK_INSET = 8;
    private static readonly IBrush[] COLORS =
    {
        new SolidColorBrush(Color.Parse("#70A887")),
        new SolidColorBrush(Color.Parse("#7399B8")),
        new SolidColorBrush(Color.Parse("#BF9A53")),
        new SolidColorBrush(Color.Parse("#A677AF")),
    };

    public static readonly StyledProperty<IReadOnlyList<double>> SplitsProperty =
        AvaloniaProperty.Register<CascadeSplitBar, IReadOnlyList<double>>(nameof(Splits), Array.Empty<double>());

    private IPointer? _pointer;
    private int _handle = -1;

    public IReadOnlyList<double> Splits
    {
        get => GetValue(SplitsProperty);
        set => SetValue(SplitsProperty, value);
    }

    static CascadeSplitBar()
    {
        AffectsRender<CascadeSplitBar>(SplitsProperty, IsFocusedProperty);
    }

    private double TrackWidth => Math.Max(1, Bounds.Width - 2 * TRACK_INSET);
    private double TrackX(double percent) => TRACK_INSET + TrackWidth * percent / 100;

    public override void Render(DrawingContext context)
    {
        base.Render(context);
        var left = TRACK_INSET;
        for (var i = 0; i <= Splits.Count && i < COLORS.Length; i++)
        {
            var right = i < Splits.Count ? TrackX(Splits[i]) : TrackX(100);
            context.DrawRectangle(COLORS[i], null, new Rect(left, 9, Math.Max(0, right - left), 16));
            left = right;
        }
        for (var i = 0; i < Splits.Count; i++)
        {
            var x = TrackX(Splits[i]);
            var active = (IsFocused || _pointer != null) && Math.Max(0, _handle) == i;
            context.DrawRectangle(Brushes.WhiteSmoke, new Pen(active ? Brushes.White : Brushes.Black, active ? 2 : 1),
                new Rect(x - 3, 5, 6, 24), 2, 2);
        }
    }

    protected override void OnPointerPressed(PointerPressedEventArgs e)
    {
        base.OnPointerPressed(e);
        if (_pointer != null || !e.GetCurrentPoint(this).Properties.IsLeftButtonPressed || DataContext is not ProjectRenderingSettingsViewModel model) return;
        var x = e.GetPosition(this).X;
        var closest = -1;
        var distance = 11.0;
        for (var i = 0; i < Splits.Count; i++)
        {
            var width = Math.Abs(TrackX(Splits[i]) - x);
            if (width >= distance) continue;
            closest = i;
            distance = width;
        }
        if (!model.BeginSplitPreview(closest)) return;
        Focus();
        _handle = closest;
        _pointer = e.Pointer;
        _pointer.Capture(this);
        InvalidateVisual();
        e.Handled = true;
    }

    protected override void OnPointerMoved(PointerEventArgs e)
    {
        base.OnPointerMoved(e);
        if (!ReferenceEquals(e.Pointer, _pointer) || DataContext is not ProjectRenderingSettingsViewModel model) return;
        model.MoveSplit(_handle, (e.GetPosition(this).X - TRACK_INSET) * 100 / TrackWidth);
        e.Handled = true;
    }

    protected override void OnPointerReleased(PointerReleasedEventArgs e)
    {
        base.OnPointerReleased(e);
        if (!ReferenceEquals(e.Pointer, _pointer)) return;
        EndDrag();
        e.Pointer.Capture(null);
        e.Handled = true;
    }

    protected override void OnPointerCaptureLost(PointerCaptureLostEventArgs e)
    {
        base.OnPointerCaptureLost(e);
        EndDrag();
    }

    protected override void OnKeyDown(KeyEventArgs e)
    {
        base.OnKeyDown(e);
        if (_pointer != null || Splits.Count == 0 || DataContext is not ProjectRenderingSettingsViewModel model) return;
        _handle = Math.Clamp(_handle, 0, Splits.Count - 1);
        switch (e.Key)
        {
            case Key.Up: _handle = Math.Max(0, _handle - 1); break;
            case Key.Down: _handle = Math.Min(Splits.Count - 1, _handle + 1); break;
            case Key.Left:
            case Key.Right:
                if (!model.BeginSplitPreview(_handle)) return;
                var step = e.KeyModifiers.HasFlag(KeyModifiers.Shift) ? 5 : 1;
                model.MoveSplit(_handle, Splits[_handle] + (e.Key == Key.Left ? -step : step));
                model.FinishSplitPreview();
                break;
            default: return;
        }
        InvalidateVisual();
        e.Handled = true;
    }

    private void EndDrag()
    {
        if (_pointer == null) return;
        _pointer = null;
        (DataContext as ProjectRenderingSettingsViewModel)?.FinishSplitPreview();
        InvalidateVisual();
    }
}
