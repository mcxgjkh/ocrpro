using Windows.Data.Pdf;
using Windows.Storage;
using Windows.Storage.Streams;

namespace OCRPro.App.Services;

/// <summary>Renders PDF pages to local PNG files with Windows.Data.Pdf (nothing leaves the device).</summary>
public static class PdfPageRenderer
{
    /// <summary>
    /// Cache directory under %LOCALAPPDATA%\OCRProData.
    /// The app is unpackaged (no package identity), so ApplicationData.Current is unavailable.
    /// </summary>
    private static string CacheDirectory
    {
        get
        {
            var root = Path.Combine(
                Environment.GetFolderPath(Environment.SpecialFolder.LocalApplicationData), "OCRProData");
            return Path.Combine(root, "Cache", "pdf_pages");
        }
    }

    public static async Task<IReadOnlyList<string>> RenderAsync(StorageFile file, int maxPages = 80)
    {
        var pdf = await PdfDocument.LoadFromFileAsync(file);
        var count = (int)Math.Min(pdf.PageCount, (uint)Math.Max(1, maxPages));
        var outputDir = CacheDirectory;
        Directory.CreateDirectory(outputDir);
        var stamp = DateTime.UtcNow.Ticks;
        var pages = new List<string>(count);
        for (uint i = 0; i < count; i++)
        {
            using var page = pdf.GetPage(i);
            using var stream = new InMemoryRandomAccessStream();
            // Render at ~2x (about 192 DPI) so OCR gets enough glyph detail.
            var options = new PdfPageRenderOptions
            {
                DestinationWidth = (uint)Math.Max(64, Math.Round(page.Size.Width * 2)),
                DestinationHeight = (uint)Math.Max(64, Math.Round(page.Size.Height * 2)),
            };
            await page.RenderToStreamAsync(stream, options);
            var length = (uint)stream.Size;
            var bytes = new byte[length];
            if (length > 0)
            {
                stream.Seek(0);
                using var reader = new DataReader(stream.GetInputStreamAt(0));
                await reader.LoadAsync(length);
                reader.ReadBytes(bytes);
            }
            var path = Path.Combine(outputDir, $"pdf_{stamp}_p{i + 1}.png");
            File.WriteAllBytes(path, bytes);
            pages.Add(path);
        }
        return pages;
    }
}
