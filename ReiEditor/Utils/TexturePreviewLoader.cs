using System.IO;
using System.Threading;
using System.Threading.Tasks;
using Avalonia;
using Avalonia.Media.Imaging;
using SkiaSharp;

namespace ReiEditor.Utils;

internal static class TexturePreviewLoader
{
    internal static Task<(Bitmap Image, PixelSize SourceSize)> LoadAsync(string path, CancellationToken token, int? maxEdge = null) =>
        Task.Run(() =>
        {
            token.ThrowIfCancellationRequested();
            if (maxEdge is not { } edge)
            {
                using var source = File.OpenRead(path);
                var bitmap = new Bitmap(source);
                return (bitmap, bitmap.PixelSize);
            }

            using var codec = SKCodec.Create(path) ?? throw new InvalidDataException("Unsupported texture preview format.");
            var size = new PixelSize(codec.Info.Width, codec.Info.Height);
            using var stream = File.OpenRead(path);
            if (size.Width <= edge && size.Height <= edge) return (new Bitmap(stream), size);

            var preview = size.Width >= size.Height ? Bitmap.DecodeToWidth(stream, edge) : Bitmap.DecodeToHeight(stream, edge);
            return (preview, size);
        }, token);
}
