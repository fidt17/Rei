using Avalonia;
using Avalonia.Controls;
using Avalonia.Headless;
using Avalonia.Headless.XUnit;
using Avalonia.Input;
using Avalonia.Interactivity;
using Avalonia.Markup.Xaml.Styling;
using Avalonia.Media;
using Avalonia.Themes.Fluent;
using Avalonia.Threading;
using ReiEditor.Tests.Infrastructure.Headless;
using ReiEditor.Views.Windows.Editor.Settings;
using ReiEditor.Views.Windows.Editor.Diagnostics;
using ReiEditor.Views.DesignSystem.Controls;

namespace ReiEditor.Tests.ViewModels.Windows.Editor.Settings;

[Collection(HeadlessCollection.NAME)]
[Trait("Category", "Headless")]
public sealed class ProjectSettingsResizeTests
{
    [AvaloniaTheory]
    [InlineData(false)]
    [InlineData(true)]
    public void AllEdgesStartResizeAndLeaveTheInteriorInteractive(bool diagnostics)
    {
        var app = Application.Current!;
        var fluent = new FluentTheme();
        var graphite = new StyleInclude(new Uri("avares://ReiEditor/"))
        {
            Source = new Uri("avares://ReiEditor/Views/DesignSystem/Graphite.axaml")
        };
        app.Styles.Add(fluent);
        app.Styles.Add(graphite);
        Window window = diagnostics ? new DiagnosticsWindowView() : new ProjectSettingsWindow();
        window.Resources.Add("Rei.Font.Body", FontFamily.Default);
        try
        {
            window.Show();
            Dispatcher.UIThread.RunJobs();
            var grips = window.GetControl<WindowResizeEdges>("ResizeEdges");
            var width = grips.Bounds.Width;
            var height = grips.Bounds.Height;
            (Point Point, WindowEdge Edge)[] hits =
            [
                (new(2, height / 2), WindowEdge.West),
                (new(width - 2, height / 2), WindowEdge.East),
                (new(width / 2, 2), WindowEdge.North),
                (new(width / 2, height - 2), WindowEdge.South),
                (new(2, 2), WindowEdge.NorthWest),
                (new(width - 2, 2), WindowEdge.NorthEast),
                (new(2, height - 2), WindowEdge.SouthWest),
                (new(width - 2, height - 2), WindowEdge.SouthEast),
            ];

            WindowEdge? handledEdge = null;
            window.AddHandler(InputElement.PointerPressedEvent, (_, e) =>
            {
                if (e is { Handled: true, Source: Border { Tag: WindowEdge edge } }) handledEdge = edge;
            }, RoutingStrategies.Bubble, handledEventsToo: true);

            foreach (var (localPoint, edge) in hits)
            {
                handledEdge = null;
                var point = grips.TranslatePoint(localPoint, window)!.Value;
                window.MouseDown(point, MouseButton.Left);
                window.MouseUp(point, MouseButton.Left);
                Assert.Equal(edge, handledEdge);
            }

            handledEdge = null;
            var west = grips.TranslatePoint(hits[0].Point, window)!.Value;
            window.MouseDown(west, MouseButton.Right);
            window.MouseUp(west, MouseButton.Right);
            Assert.Null(handledEdge);
            Assert.False(window.InputHitTest(new Point(width / 2, height / 2)) is Border { Tag: WindowEdge });

            window.WindowState = WindowState.Maximized;
            Assert.False(grips.IsVisible);
            window.WindowState = WindowState.Normal;
            Assert.True(grips.IsVisible);
            window.CanResize = false;
            Assert.False(grips.IsVisible);
        }
        finally
        {
            window.Close();
            app.Styles.Remove(graphite);
            app.Styles.Remove(fluent);
        }
    }
}
