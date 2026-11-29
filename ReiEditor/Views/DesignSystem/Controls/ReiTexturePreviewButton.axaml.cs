using System;
using System.IO;
using System.Threading;
using System.Threading.Tasks;
using Avalonia;
using Avalonia.Automation;
using Avalonia.Controls;
using Avalonia.Media.Imaging;
using ReiEditor.Utils;

namespace ReiEditor.Views.DesignSystem.Controls;

public sealed partial class ReiTexturePreviewButton : UserControl
{
    public static readonly StyledProperty<string?> PreviewPathProperty =
        AvaloniaProperty.Register<ReiTexturePreviewButton, string?>(nameof(PreviewPath));

    public string? PreviewPath
    {
        get => GetValue(PreviewPathProperty);
        set => SetValue(PreviewPathProperty, value);
    }

    private const int PREVIEW_MAX_EDGE = 384;

    private bool _attached;
    private CancellationTokenSource? _load;
    private Bitmap? _bitmap;

    public ReiTexturePreviewButton()
    {
        InitializeComponent();
        IsVisible = false;
        AutomationProperties.SetName(PreviewButton, "Enlarge texture");
    }

    protected override void OnAttachedToVisualTree(VisualTreeAttachmentEventArgs e)
    {
        base.OnAttachedToVisualTree(e);
        _attached = true;
        Refresh();
    }

    protected override void OnDetachedFromVisualTree(VisualTreeAttachmentEventArgs e)
    {
        _attached = false;
        Refresh();
        base.OnDetachedFromVisualTree(e);
    }

    protected override void OnPropertyChanged(AvaloniaPropertyChangedEventArgs change)
    {
        base.OnPropertyChanged(change);
        if (change.Property == PreviewPathProperty && _attached) Refresh();
    }

    private void Refresh()
    {
        _load?.Cancel();
        _load?.Dispose();
        _load = null;
        PreviewButton.Flyout?.Hide();
        Thumbnail.Source = PreviewImage.Source = null;
        _bitmap?.Dispose();
        _bitmap = null;
        IsVisible = false;
        if (!_attached || string.IsNullOrWhiteSpace(PreviewPath)) return;

        _load = new CancellationTokenSource();
        _ = LoadAsync(PreviewPath, _load.Token);
    }

    private async Task LoadAsync(string path, CancellationToken token)
    {
        Bitmap bitmap;
        PixelSize sourceSize;
        try
        {
            (bitmap, sourceSize) = await TexturePreviewLoader.LoadAsync(path, token, PREVIEW_MAX_EDGE);
        }
        catch (OperationCanceledException)
        {
            return;
        }
        catch (Exception)
        {
            return;
        }

        if (token.IsCancellationRequested)
        {
            bitmap.Dispose();
            return;
        }

        _bitmap = bitmap;
        Thumbnail.Source = PreviewImage.Source = bitmap;
        Description.Text = $"{Path.GetFileName(path)} · {sourceSize.Width} × {sourceSize.Height} px";
        IsVisible = true;
    }
}
