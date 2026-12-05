using Avalonia;
using Avalonia.Controls;
using Avalonia.Headless.XUnit;
using Avalonia.Markup.Xaml.Styling;
using Avalonia.Media;
using Avalonia.Themes.Fluent;
using Avalonia.Threading;
using ReiEditor.Tests.Infrastructure.Headless;
using ReiEditor.Views.Windows.Editor.Monitor.Drawers;

namespace ReiEditor.Tests.ViewModels.Windows.Editor.Monitor;

[Collection(HeadlessCollection.NAME)]
public sealed class TextureMonitorDrawerTests
{
    [AvaloniaTheory]
    [InlineData(120, 120)]
    [InlineData(640, 160)]
    [InlineData(160, 640)]
    public void PreviewFitsTextureAndKeepsCheckerboardWithinImageBounds(int width, int height)
    {
        var app = Application.Current!;
        var fluent = new FluentTheme();
        var graphite = new StyleInclude(new Uri("avares://ReiEditor/"))
        {
            Source = new Uri("avares://ReiEditor/Views/DesignSystem/Graphite.axaml"),
        };
        app.Styles.Add(fluent);
        app.Styles.Add(graphite);
        var drawer = new TextureMonitorDrawer();
        var frame = drawer.GetControl<Border>("PreviewFrame");
        var surface = drawer.GetControl<Border>("TransparencySurface");
        var image = drawer.GetControl<Image>("TextureImage");
        image.Source = new DrawingImage
        {
            Drawing = new GeometryDrawing
            {
                Brush = new SolidColorBrush(Color.FromArgb(128, 190, 105, 48)),
                Geometry = new RectangleGeometry(new Rect(0, 0, width, height)),
            },
        };
        frame.IsVisible = true;
        var window = new Window { Content = drawer, Width = 360, Height = 460 };

        try
        {
            window.Show();
            VerifyLayout();
            window.Width = 240;
            VerifyLayout();

            Assert.True(surface.TryFindResource("Rei.TextureCheckerboard", out var checkerboard));
            Assert.IsType<DrawingBrush>(checkerboard);
            Assert.Same(checkerboard, surface.Background);
            Assert.Equal(Color.Parse("#101010"), Assert.IsAssignableFrom<ISolidColorBrush>(frame.Background).Color);
        }
        finally
        {
            window.Close();
            app.Styles.Remove(graphite);
            app.Styles.Remove(fluent);
        }

        void VerifyLayout()
        {
            Dispatcher.UIThread.RunJobs();
            window.UpdateLayout();
            Assert.InRange(Math.Abs(surface.Bounds.Width - image.Bounds.Width), 0, 1);
            Assert.InRange(Math.Abs(surface.Bounds.Height - image.Bounds.Height), 0, 1);
            Assert.InRange(Math.Abs(image.Bounds.Width - image.Bounds.Height * width / height), 0, 2);
            Assert.InRange(image.Bounds.Height, 1, 320);
            Assert.InRange(image.Bounds.Width, 1, frame.Bounds.Width - 16);
        }
    }
}
