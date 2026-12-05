using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.Globalization;
using System.Linq;
using Avalonia;
using Avalonia.Controls;
using Avalonia.Media;
using ReiEditor.ViewModels.Windows.Editor.Diagnostics;

namespace ReiEditor.Views.Windows.Editor.Diagnostics;

public sealed class FrameTimeChart : Control
{
    public static readonly StyledProperty<IReadOnlyList<FrameTimeSample>> SamplesProperty = AvaloniaProperty.Register<FrameTimeChart, IReadOnlyList<FrameTimeSample>>(nameof(Samples), Array.Empty<FrameTimeSample>());
    public static readonly StyledProperty<int> TargetFpsProperty = AvaloniaProperty.Register<FrameTimeChart, int>(nameof(TargetFps), 60);
    public static readonly StyledProperty<bool> IsFrozenProperty = AvaloniaProperty.Register<FrameTimeChart, bool>(nameof(IsFrozen));
    public static readonly StyledProperty<bool> IsLiveProperty = AvaloniaProperty.Register<FrameTimeChart, bool>(nameof(IsLive));

    private static readonly IBrush GRID_FALLBACK = new SolidColorBrush(Color.Parse("#2D2D2D"));
    private static readonly Typeface FONT = new("Segoe UI");

    public IReadOnlyList<FrameTimeSample> Samples { get => GetValue(SamplesProperty); set => SetValue(SamplesProperty, value); }
    public int TargetFps { get => GetValue(TargetFpsProperty); set => SetValue(TargetFpsProperty, value); }

    public bool IsFrozen { get => GetValue(IsFrozenProperty); set => SetValue(IsFrozenProperty, value); }
    public bool IsLive { get => GetValue(IsLiveProperty); set => SetValue(IsLiveProperty, value); }

    private TimeSpan _scrollDuration;
    private long? _scrollStarted;
    private double _scrollLag;
    private bool _framePending;
    private FrameTimeSample? _departingSample;

    static FrameTimeChart() => AffectsRender<FrameTimeChart>(SamplesProperty, TargetFpsProperty);

    internal double DisplayedEndSeconds => Samples.Count == 0 ? 0 : Samples[^1].Seconds - ScrollLag;

    private double ScrollLag => _scrollStarted is { } timestamp
        ? _scrollLag * (1 - Math.Clamp(Stopwatch.GetElapsedTime(timestamp) / _scrollDuration, 0, 1))
        : _scrollLag;

    private bool CanAnimate => IsLive && !IsFrozen && IsEffectivelyVisible
        && TopLevel.GetTopLevel(this) is Window { WindowState: not WindowState.Minimized } window
        && window.Classes.Contains("rei-motion");

    protected override void OnPropertyChanged(AvaloniaPropertyChangedEventArgs change)
    {
        base.OnPropertyChanged(change);
        if (change.Property == SamplesProperty && change.GetOldValue<IReadOnlyList<FrameTimeSample>>() is { } previous)
            Advance(previous);
        else if (change.Property == IsFrozenProperty)
        {
            if (IsFrozen)
            {
                _scrollLag = ScrollLag;
                _scrollStarted = null;
            }
            else if (CanAnimate && _scrollLag > 0)
            {
                _scrollStarted = Stopwatch.GetTimestamp();
                RequestFrame();
            }

            InvalidateVisual();
        }
        else if (change.Property == IsLiveProperty && !IsLive && !IsFrozen)
        {
            StopScroll();
            InvalidateVisual();
        }
    }

    private void Advance(IReadOnlyList<FrameTimeSample> previous)
    {
        if (!CanAnimate || previous.Count == 0 || Samples.Count < 2 || previous[^1] != Samples[^2])
        {
            StopScroll();
            return;
        }

        var seconds = Samples[^1].Seconds - previous[^1].Seconds;
        if (seconds <= 0 || seconds > FrameTimeHistory.MAX_GAP_SECONDS)
        {
            StopScroll();
            return;
        }

        _departingSample = null;
        for (var i = 1; i < previous.Count; i++)
        {
            if (previous[i].Seconds != Samples[0].Seconds) continue;
            _departingSample = previous[i - 1];
            break;
        }
        _scrollLag = ScrollLag + seconds;
        _scrollDuration = TimeSpan.FromSeconds(Math.Clamp(seconds, 0.1, 0.5));
        _scrollStarted = Stopwatch.GetTimestamp();
        RequestFrame();
    }

    private void StopScroll()
    {
        _scrollStarted = null;
        _scrollLag = 0;
        _departingSample = null;
    }

    private void RequestFrame()
    {
        if (_framePending || TopLevel.GetTopLevel(this) is not { } topLevel) return;
        _framePending = true;
        topLevel.RequestAnimationFrame(_ =>
        {
            _framePending = false;
            if (!_scrollStarted.HasValue) return;
            if (CanAnimate && ScrollLag > 0) RequestFrame();
            else StopScroll();
            InvalidateVisual();
        });
    }

    public override void Render(DrawingContext context)
    {
        base.Render(context);
        if (Bounds.Width < 120 || Bounds.Height < 60) return;
        var plot = new Rect(42, 6, Bounds.Width - 54, Bounds.Height - 30);
        var budget = 1000.0 / Math.Max(1, TargetFps);
        var maximum = Math.Max(40, Math.Ceiling(Math.Min(1e6, Math.Max(budget, Samples.Count > 0 ? Samples.Max(sample => sample.Milliseconds) : 0)) * 1.2 / 10) * 10);
        var end = DisplayedEndSeconds;
        var grid = this.TryFindResource("Rei.Border", out var brush) && brush is IBrush resource ? resource : GRID_FALLBACK;
        double y(double milliseconds) => plot.Bottom - Math.Clamp(milliseconds / maximum, 0, 1) * plot.Height;
        double x(double seconds) => plot.Right - (end - seconds) / FrameTimeHistory.WINDOW_SECONDS * plot.Width;
        for (var index = 0; index <= 2; index++)
        {
            var value = maximum * index / 2;
            context.DrawLine(new Pen(grid, 1), new Point(plot.Left, y(value)), new Point(plot.Right, y(value)));
            DrawLabel(context, index == 2 ? $"{ProfilingPresentation.Number(value, "0")} ms" : ProfilingPresentation.Number(value, "0"), 2, y(value) - 6);
        }
        for (var index = 0; index <= 4; index++)
        {
            var position = plot.Left + index * plot.Width / 4;
            context.DrawLine(new Pen(grid, 1), new Point(position, plot.Top), new Point(position, plot.Bottom));
            var text = index == 4 ? "0 s" : $"−{20 - index * 5} s";
            DrawLabel(context, text, Math.Clamp(position - 14, 0, Bounds.Width - 30), plot.Bottom + 5);
        }
        context.DrawLine(new Pen(ProfilingPresentation.NEUTRAL, 1, DashStyle.Dash), new Point(plot.Left, y(budget)), new Point(plot.Right, y(budget)));
        using (context.PushClip(plot))
        {
            var previous = _departingSample;
            foreach (var current in Samples)
            {
                var color = ProfilingPresentation.FrameColor(current.Milliseconds, TargetFps);
                var point = new Point(x(current.Seconds), y(current.Milliseconds));
                if (previous is { } sample && current.Seconds - sample.Seconds <= FrameTimeHistory.MAX_GAP_SECONDS)
                    context.DrawLine(new Pen(color, 1.5), new Point(x(sample.Seconds), y(sample.Milliseconds)), point);
                else
                    context.DrawEllipse(color, null, point, 2, 2);
                previous = current;
            }
            if (Samples.Count > 0)
            {
                var last = Samples[^1];
                context.DrawEllipse(ProfilingPresentation.FrameColor(last.Milliseconds, TargetFps), null, new Point(x(last.Seconds), y(last.Milliseconds)), 2, 2);
            }
        }
        if (Samples.Count == 0) DrawLabel(context, "Waiting for samples", plot.Left + 8, plot.Top + 8);
    }

    private static void DrawLabel(DrawingContext context, string text, double x, double y)
    {
        var label = new FormattedText(text, CultureInfo.InvariantCulture, FlowDirection.LeftToRight, FONT, 11, ProfilingPresentation.NEUTRAL);
        context.DrawText(label, new Point(x, y));
    }
}
