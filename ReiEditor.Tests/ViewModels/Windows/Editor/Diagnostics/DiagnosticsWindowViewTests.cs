using Avalonia;
using Avalonia.Automation;
using Avalonia.Controls;
using Avalonia.Controls.Primitives;
using Avalonia.Controls.Presenters;
using Avalonia.Headless;
using Avalonia.Headless.XUnit;
using Avalonia.Input;
using Avalonia.Markup.Xaml.Styling;
using Avalonia.Themes.Fluent;
using Avalonia.Threading;
using Avalonia.Media;
using Avalonia.VisualTree;
using System.Text.Json;
using ReiEditor.Models.Services.Engine.Profiling;
using ReiEditor.ViewModels.Windows.Editor;
using ReiEditor.ViewModels.Windows.Editor.Diagnostics;
using ReiEditor.Tests.Infrastructure.Headless;
using ReiEditor.Utils;
using ReiEditor.Views.Windows.Editor.Diagnostics;
using ReiEditor.Views.DesignSystem.Controls;
using ReiEditor.Views.Windows.Editor;
using ReiEditor.Views.Windows.Editor.Playmode;

namespace ReiEditor.Tests.ViewModels.Windows.Editor.Diagnostics;

[Collection(HeadlessCollection.NAME)]
[Trait("Category", "Headless")]
public sealed class DiagnosticsWindowViewTests
{
    private sealed class Profiling : IEngineProfilingService
    {
        public bool ContinuousEnabled { get; private set; }
        public List<bool> Controls { get; } = new();
        public JsonElement Read(string source, string view, string? expectedSessionId, int limit) => JsonSerializer.SerializeToElement(new ProfilingSnapshot
        {
            Status = "ok", SessionId = "123", EngineMode = "PlayMode", CompletedFrames = 120, SampleFrames = 120,
            CompleteData = true, ContinuousEnabled = ContinuousEnabled, AverageFrameMs = 20, MaxFrameMs = 30, Fps = 50,
            Metrics = Enumerable.Range(0, 30)
                .Select(index => new ProfilingMetric { Name = $"Rei.Render.{index:D2}", Kind = "scope", Calls = 120, AverageExclusiveMs = 0.5 + index / 4.0 })
                .Concat(new[]
                {
                    new ProfilingMetric { Name = "Rei.Draw.Calls", Kind = "counter", AverageValue = 210, Value = 25200 },
                    new ProfilingMetric { Name = "Rei.Draw.Triangles", Kind = "counter", AverageValue = 12500 },
                    new ProfilingMetric { Name = "Rei.Draw.SubmittedVertices", Kind = "counter", AverageValue = 18300 },
                    new ProfilingMetric { Name = "Rei.Render.Geometry.MeshDraws", Kind = "counter", AverageValue = 148.5 },
                    new ProfilingMetric { Name = "Rei.Render.Geometry.CulledMeshes", Kind = "counter", AverageValue = 120.5 },
                    new ProfilingMetric { Name = "Rei.Render.Shadows.MeshDraws", Kind = "counter", AverageValue = 60 }
                }).ToArray()
        });
        public JsonElement StartCapture(int frameCount) => throw new NotSupportedException();
        public JsonElement SetContinuous(bool enabled, string? expectedSessionId)
        {
            Assert.Equal("123", expectedSessionId);
            Controls.Add(enabled);
            ContinuousEnabled = enabled;
            return Read("runtime", "recent", expectedSessionId, 256);
        }
    }

    [AvaloniaFact]
    public void GraphiteWindowKeepsRecordingAndScopeActionsUsable()
    {
        var theme = new FluentTheme();
        var styles = new StyleInclude(new Uri("avares://ReiEditor/")) { Source = new Uri("avares://ReiEditor/Views/DesignSystem/Graphite.axaml") };
        Application.Current!.Styles.Add(theme);
        Application.Current.Styles.Add(styles);
        var graphite = new StyleInclude(new Uri("avares://ReiEditor/")) { Source = new Uri("avares://ReiEditor/Views/DesignSystem/Graphite.axaml") };
        Application.Current.Styles.Add(graphite);
        Application.Current.Resources.Add("Rei.Font.Body", FontFamily.Default);
        var profiling = new Profiling();
        using var vm = new DiagnosticsWindowViewModel(profiling);
        vm.Refresh();
        var window = new DiagnosticsWindowView { Width = 840, Height = 560, DataContext = vm };
        try
        {
            window.Show();
            Dispatcher.UIThread.RunJobs();
            var start = window.FindControl<Button>("StartLiveButton")!;
            var stop = window.FindControl<Button>("StopLiveButton")!;
            Assert.Null(window.FindControl<Button>("CaptureButton"));
            Assert.Empty(window.GetVisualDescendants().OfType<CheckBox>());
            Assert.Equal(2, window.GetVisualDescendants().OfType<ComboBox>().Count());
            Assert.DoesNotContain(window.GetVisualDescendants().OfType<Button>(), button => button.Content is "Re-sort" or "Capture");
            var export = window.FindControl<Button>("ExportButton")!;
            Assert.Equal(28, start.Bounds.Height);
            Assert.True(start.IsVisible);
            Assert.False(stop.IsVisible);
            Assert.True(export.Bounds.Width > 0);
            Assert.True(window.FindControl<ListBox>("ScopeList")!.Bounds.Height > 100);
            Assert.True(window.FindControl<ListBox>("CounterList") != null);
            Assert.True(window.CanResize);
            Assert.True(export.IsEnabled);
            var startRight = start.TranslatePoint(new Point(start.Bounds.Width, 0), window)!.Value.X;
            var exportLeft = export.TranslatePoint(new Point(0, 0), window)!.Value.X;
            Assert.True(startRight < exportLeft);
            var summary = window.FindControl<Border>("SummaryPanel")!;
            var rendering = window.FindControl<Border>("RenderingPanel")!;
            Assert.True(summary.TranslatePoint(new Point(summary.Bounds.Width, 0), window)!.Value.X <= rendering.TranslatePoint(default, window)!.Value.X);
            Assert.Equal("210", window.FindControl<TextBlock>("DrawCallsValue")!.Text);
            Assert.Equal("12,500", window.FindControl<TextBlock>("TrianglesValue")!.Text);
            Assert.Equal("18,300", window.FindControl<TextBlock>("VerticesValue")!.Text);
            Assert.Equal("148.5", window.FindControl<TextBlock>("SceneMeshDrawsValue")!.Text);
            Assert.Equal("120.5", window.FindControl<TextBlock>("CulledMeshesValue")!.Text);
            Assert.Equal("60", window.FindControl<TextBlock>("ShadowMeshDrawsValue")!.Text);
            var toolbar = window.FindControl<Grid>("RecordingToolbar")!;
            Assert.True(toolbar.TranslatePoint(new Point(0, toolbar.Bounds.Height), window)!.Value.Y < summary.TranslatePoint(default, window)!.Value.Y);
            var scopes = window.FindControl<ListBox>("ScopeList")!;
            var first = (ListBoxItem)scopes.ContainerFromIndex(0)!;
            var second = (ListBoxItem)scopes.ContainerFromIndex(1)!;
            var firstBar = Assert.Single(first.GetVisualDescendants().OfType<ProgressBar>());
            var secondBar = Assert.Single(second.GetVisualDescendants().OfType<ProgressBar>());
            Assert.Equal(vm.Scopes[0].CostBarWidth, firstBar.Value);
            Assert.True(firstBar.Value > secondBar.Value);
            Assert.Equal(120, firstBar.Maximum);
            Assert.Equal(Color.Parse("#E87879"), Assert.IsAssignableFrom<ISolidColorBrush>(firstBar.Foreground).Color);
            // Numeric headings and values share the same right edge, including with scrolling rows.
            var headerTexts = window.FindControl<Border>("ScopeHeader")!.GetVisualDescendants().OfType<TextBlock>().ToArray();
            var rowTexts = first.GetVisualDescendants().OfType<TextBlock>().ToArray();
            foreach (var pair in new[] { (vm.ExclusiveHeading, 1), (vm.InclusiveHeading, 2), (vm.MaximumHeading, 3), (vm.CallsHeading, 4) })
            {
                var heading = headerTexts.Single(text => text.Text == pair.Item1);
                var value = rowTexts[pair.Item2];
                var headingRight = heading.TranslatePoint(new Point(heading.Bounds.Width, 0), window)!.Value.X;
                var valueRight = value.TranslatePoint(new Point(value.Bounds.Width, 0), window)!.Value.X;
                Assert.InRange(Math.Abs(headingRight - valueRight), 0, 6);
            }
            // Global hover borders must not resize sorting headers or shift the table.
            var header = window.FindControl<Border>("ScopeHeader")!;
            var headerHeight = header.Bounds.Height;
            var rowsTop = scopes.TranslatePoint(default, window)!.Value.Y;
            foreach (var button in header.GetVisualDescendants().OfType<Button>())
            {
                var point = button.TranslatePoint(new Point(button.Bounds.Width / 2, button.Bounds.Height / 2), window)!.Value;
                window.MouseMove(point);
                Dispatcher.UIThread.RunJobs();
                Assert.True(button.IsPointerOver);
                Assert.Equal(headerHeight, header.Bounds.Height);
                Assert.Equal(rowsTop, scopes.TranslatePoint(default, window)!.Value.Y);
                window.MouseDown(point, MouseButton.Left);
                Dispatcher.UIThread.RunJobs();
                Assert.Equal(headerHeight, header.Bounds.Height);
                window.MouseUp(point, MouseButton.Left);
                Dispatcher.UIThread.RunJobs();
            }
            void Click(Button button)
            {
                var point = button.TranslatePoint(new Point(button.Bounds.Width / 2, button.Bounds.Height / 2), window)!.Value;
                window.MouseMove(point);
                window.MouseDown(point, MouseButton.Left);
                window.MouseUp(point, MouseButton.Left);
                Dispatcher.UIThread.RunJobs();
            }
            Click(start);
            Assert.True(vm.IsLive);
            Assert.False(start.IsVisible);
            Assert.True(stop.IsVisible);
            Assert.Equal(28, stop.Bounds.Height);
            Click(stop);
            Assert.False(vm.IsLive);
            Assert.True(start.IsVisible);
            Assert.False(stop.IsVisible);
            Assert.Equal(new[] { true, false }, profiling.Controls);
            var selected = scopes.SelectedItem = vm.Scopes[0];
            var listHeight = scopes.Bounds.Height;
            vm.ShowTrend = false;
            Dispatcher.UIThread.RunJobs();
            Assert.False(window.FindControl<FrameTimeChart>("TrendChart")!.IsVisible);
            Assert.True(scopes.Bounds.Height > listHeight + 80);
            vm.Refresh();
            Dispatcher.UIThread.RunJobs();
            Assert.Same(selected, scopes.SelectedItem);
            foreach (var toggle in window.GetVisualDescendants().OfType<ToggleButton>().Where(button => button.Content is "CPU scopes" or "Counters" or "Freeze" or "Resume"))
            {
                var presenter = toggle.GetVisualDescendants().OfType<ContentPresenter>().First(child => child.Name == "PART_ContentPresenter");
                Assert.Equal(Color.Parse("#F0EFEC"), ((ISolidColorBrush)presenter.Foreground!).Color);
            }
            vm.ShowCountersCommand.Execute(null);
            vm.IsFrozen = true;
            Dispatcher.UIThread.RunJobs();
            Assert.True(window.FindControl<ListBox>("CounterList")!.IsVisible);
            foreach (var toggle in window.GetVisualDescendants().OfType<ToggleButton>().Where(button => button.Content is "CPU scopes" or "Counters" or "Freeze" or "Resume"))
            {
                var presenter = toggle.GetVisualDescendants().OfType<ContentPresenter>().First(child => child.Name == "PART_ContentPresenter");
                Assert.Equal(Color.Parse("#F0EFEC"), ((ISolidColorBrush)presenter.Foreground!).Color);
            }
            window.Width = 1200;
            window.Height = 760;
            Dispatcher.UIThread.RunJobs();
            Assert.True(window.FindControl<ListBox>("CounterList")!.Bounds.Height > 300);
        }
        finally
        {
            window.Close();
            Application.Current.Resources.Remove("Rei.Font.Body");
            Application.Current.Styles.Remove(graphite);
            Application.Current.Styles.Remove(styles);
            Application.Current.Styles.Remove(theme);
        }
    }

    [AvaloniaFact]
    public async Task TrendMovesBetweenRealTimestampsAndFreezesAtItsCurrentPosition()
    {
        var theme = new FluentTheme();
        Application.Current!.Styles.Add(theme);
        var first = new FrameTimeSample(1, 10);
        var second = new FrameTimeSample(1.5, 14);
        var chart = new FrameTimeChart { Samples = new[] { first }, IsLive = true };
        var window = new Window { Content = chart, Width = 600, Height = 160 };
        window.Classes.Add("rei-motion");
        try
        {
            window.Show();
            Dispatcher.UIThread.RunJobs();
            chart.Samples = new[] { first, second };
            Assert.InRange(chart.DisplayedEndSeconds, 1, 1.49);
            await Task.Delay(80);
            chart.IsFrozen = true;
            var held = chart.DisplayedEndSeconds;
            Assert.InRange(held, 1.02, 1.49);
            await Task.Delay(80);
            Assert.Equal(held, chart.DisplayedEndSeconds);

            chart.IsFrozen = false;
            var afterGap = new FrameTimeSample(4, 12);
            chart.Samples = new[] { first, second, afterGap };
            Assert.Equal(afterGap.Seconds, chart.DisplayedEndSeconds);
            window.Classes.Remove("rei-motion");
            var last = new FrameTimeSample(4.5, 14);
            chart.Samples = new[] { afterGap, last };
            Assert.Equal(last.Seconds, chart.DisplayedEndSeconds);
        }
        finally
        {
            window.Close();
            Application.Current!.Styles.Remove(theme);
        }
    }
    [AvaloniaTheory]
    [InlineData(1040, false)]
    [InlineData(490, true)]
    public void MainEditorToolbarKeepsFileAndWindowActionsAccessible(double width, bool compact)
    {
        var theme = new FluentTheme();
        var graphite = new StyleInclude(new Uri("avares://ReiEditor/")) { Source = new Uri("avares://ReiEditor/Views/DesignSystem/Graphite.axaml") };
        var app = Application.Current!;
        app.Styles.Add(theme);
        app.Styles.Add(graphite);
        app.Resources.Add("Rei.Font.Body", FontFamily.Default);
        var window = new ProjectEditorWindow
        {
            Width = width,
            Height = 760,
            WindowState = WindowState.Normal,
            DataContext = new ProjectEditorWindowViewModel()
        };
        try
        {
            window.Show();
            Dispatcher.UIThread.RunJobs();
            Assert.Equal(SystemDecorations.BorderOnly, window.SystemDecorations);
            Assert.Equal(Color.Parse("#181818"), Assert.IsAssignableFrom<ISolidColorBrush>(window.Background).Color);
            var chrome = Assert.Single(window.GetVisualDescendants().OfType<WindowTitleBar>());
            var toolbar = Assert.Single(window.GetVisualDescendants().OfType<ProjectEditorToolbar>());
            var playmode = Assert.Single(toolbar.GetVisualDescendants().OfType<PlaymodePanelView>());
            var play = playmode.GetControl<Button>("PlayButton");
            var save = toolbar.GetControl<Button>("SaveButton");
            var scene = toolbar.GetControl<TextBlock>("SceneTitle");
            var more = toolbar.GetControl<Button>("OverflowButton");
            var build = toolbar.GetControl<Button>("BuildButton");
            play.Command = new RelayCommand();
            save.Command = new RelayCommand();
            build.Command = new RelayCommand();
            Dispatcher.UIThread.RunJobs();
            AvaloniaHeadlessPlatform.ForceRenderTimerTick(2);
            Assert.True(play.IsEffectivelyVisible);
            Assert.True(save.IsEffectivelyVisible);
            Assert.False(playmode.GetControl<Button>("StopButton").IsEffectivelyVisible);
            Assert.Equal(!compact, build.IsEffectivelyVisible);
            foreach (var action in new[] { play, save, more })
                Assert.Equal(28, action.Bounds.Height);
            Assert.Equal(28, build.Height);
            Assert.Equal(28, more.Bounds.Width);
            Assert.Equal(!compact, save.GetVisualDescendants().OfType<TextBlock>().Single(block => block.Text == "Save").IsVisible);
            Assert.Equal(!compact, play.GetVisualDescendants().OfType<TextBlock>().Single(block => block.Text == "Play").IsVisible);
            Assert.True(scene.TranslatePoint(default, window)!.Value.X < play.TranslatePoint(default, window)!.Value.X);
            Assert.True(play.TranslatePoint(default, window)!.Value.X < save.TranslatePoint(default, window)!.Value.X);
            Assert.True(chrome.Bounds.Bottom < toolbar.TranslatePoint(default, window)!.Value.Y + 1);

            var maximize = chrome.GetControl<Button>("MaximizeButton");
            AssertSnapHover(window, play, Color.Parse("#E7E6E2"), Color.Parse("#F5F4F0"));
            AssertSnapHover(window, save, Color.Parse("#232323"), Color.Parse("#303030"));
            if (!compact) AssertSnapHover(window, build, Color.Parse("#232323"), Color.Parse("#303030"));
            AssertSnapHover(window, more, Colors.Transparent, Color.Parse("#303030"));
            AssertSnapHover(window, chrome.GetControl<Button>("MinimizeButton"), Colors.Transparent, Color.Parse("#303030"));
            AssertSnapHover(window, maximize, Colors.Transparent, Color.Parse("#303030"));
            AssertSnapHover(window, chrome.GetControl<Button>("CloseButton"), Colors.Transparent, Color.Parse("#E87879"));

            var menu = Assert.IsType<MenuFlyout>(more.Flyout);
            menu.ShowAt(more);
            Dispatcher.UIThread.RunJobs();
            Assert.Equal(compact, toolbar.GetControl<MenuItem>("BuildMenuItem").IsEffectivelyVisible);
            Assert.Equal(new[] { "Import", "Diagnostics", "Release", "Project settings", "Editor settings" },
                menu.Items.OfType<MenuItem>().Where(item => item.IsVisible && !Equals(item.Header, "Build")).Select(item => item.Header));
            menu.Hide();
            Dispatcher.UIThread.RunJobs();

            var point = Assert.IsType<Point>(maximize.TranslatePoint(new Point(maximize.Bounds.Width / 2, maximize.Bounds.Height / 2), window));
            window.MouseDown(point, MouseButton.Left);
            window.MouseUp(point, MouseButton.Left);
            Dispatcher.UIThread.RunJobs();
            Assert.Equal(WindowState.Maximized, window.WindowState);
            Assert.Equal("Restore", AutomationProperties.GetName(maximize));
        }
        finally
        {
            window.Close();
            app.Resources.Remove("Rei.Font.Body");
            app.Styles.Remove(graphite);
            app.Styles.Remove(theme);
        }
    }

    private static void AssertSnapHover(Window window, Button button, Color idle, Color hover)
    {
        Assert.True(button.IsEffectivelyEnabled, $"{button.Name} is disabled.");
        var presenter = Assert.Single(button.GetVisualDescendants().OfType<ContentPresenter>(),
            candidate => candidate.Name == "PART_ContentPresenter");
        var center = Assert.IsType<Point>(button.TranslatePoint(new Point(button.Bounds.Width / 2, button.Bounds.Height / 2), window));
        var outside = new Point(window.Bounds.Width / 2, window.Bounds.Height - 8);

        for (var pass = 0; pass < 3; pass++)
        {
            window.MouseMove(center);
            AssertStableBackground(presenter, hover);
            window.MouseMove(outside);
            AssertStableBackground(presenter, idle);
        }
    }

    private static void AssertStableBackground(ContentPresenter presenter, Color expected)
    {
        for (var frame = 0; frame < 3; frame++)
        {
            Dispatcher.UIThread.RunJobs();
            Assert.Equal(expected, Assert.IsAssignableFrom<ISolidColorBrush>(presenter.Background).Color);
            AvaloniaHeadlessPlatform.ForceRenderTimerTick(1);
        }
    }
}
