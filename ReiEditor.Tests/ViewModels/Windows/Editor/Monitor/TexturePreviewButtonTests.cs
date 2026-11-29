using Avalonia;
using Avalonia.Controls;
using Avalonia.Headless;
using Avalonia.Headless.XUnit;
using Avalonia.Input;
using Avalonia.Markup.Xaml.Styling;
using Avalonia.Media.Imaging;
using Avalonia.Themes.Fluent;
using Avalonia.Threading;
using ReiEditor.Tests.Infrastructure.Headless;
using ReiEditor.Views.DesignSystem.Controls;
using SkiaSharp;

namespace ReiEditor.Tests.ViewModels.Windows.Editor.Monitor;

[Collection(HeadlessCollection.NAME)]
public sealed class TexturePreviewButtonTests
{
    [AvaloniaFact]
    public async Task AssignedTextureShowsCompactThumbnailAndClearingClosesPreview()
    {
        var path = Path.Combine(Path.GetTempPath(), $"{Guid.NewGuid():N}.png");
        using (var pixels = new SKBitmap(480, 120))
        using (var image = SKImage.FromBitmap(pixels))
        using (var png = image.Encode(SKEncodedImageFormat.Png, 100))
        using (var stream = File.Create(path))
        {
            png.SaveTo(stream);
        }

        var app = Application.Current!;
        var theme = new FluentTheme();
        var graphite = new StyleInclude(new Uri("avares://ReiEditor/")) { Source = new Uri("avares://ReiEditor/Views/DesignSystem/Graphite.axaml") };
        app.Styles.Add(theme);
        app.Styles.Add(graphite);
        var preview = new ReiTexturePreviewButton();
        var window = new Window { Content = preview, Width = 320, Height = 520 };
        try
        {
            window.Show();
            Assert.False(preview.IsVisible);
            preview.PreviewPath = path;
            using var timeout = new CancellationTokenSource(TimeSpan.FromSeconds(5));
            while (!preview.IsVisible) await Task.Delay(15, timeout.Token);
            window.UpdateLayout();

            var button = preview.GetControl<Button>("PreviewButton");
            Assert.Equal(new Size(42, 30), button.Bounds.Size);
            var point = button.TranslatePoint(new Point(21, 15), window)!.Value;
            window.MouseMove(point);
            window.MouseDown(point, MouseButton.Left);
            window.MouseUp(point, MouseButton.Left);
            Dispatcher.UIThread.RunJobs();
            Assert.True(button.Flyout!.IsOpen);
            Assert.Contains("480 × 120 px", preview.GetControl<TextBlock>("Description").Text);
            var fullImage = preview.GetControl<Image>("PreviewImage");
            Assert.IsType<Bitmap>(fullImage.Source);

            preview.PreviewPath = null;
            Assert.False(button.Flyout.IsOpen);
            Assert.False(preview.IsVisible);
            Assert.Null(fullImage.Source);
        }
        finally
        {
            window.Close();
            app.Styles.Remove(graphite);
            app.Styles.Remove(theme);
            File.Delete(path);
        }
    }
}
