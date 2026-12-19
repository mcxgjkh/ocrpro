using System.Runtime.InteropServices.WindowsRuntime;
using Windows.Data.Pdf;
using Windows.Storage;
using Windows.Storage.Streams;

namespace OCRPro.App.Services;

/// <summary>Renders PDF pages to local PNG files with Windows.Data.Pdf (nothing leaves the device).</summary>
public static class PdfPageRenderer
{
    public static async Task<IReadOnlyList<string>> RenderAsync(StorageFile file, int maxPages = 80)
    {
        var pdf = await PdfDocument.LoadFromFileAsync(file);
        var count = (int)Math.Min(pdf.PageCount, (uint)Math.Max(1, maxPages));
        var outputDir = Path.Combine(ApplicationData.Current.LocalFolder.Path, "Cache", "pdf_pages");
        Directory.CreateDirectory(outputDir);
        var stamp = DateTime.UtcNow.Ticks;
        var pages = new List<string>(count);
        for (uint i = 0; i < count; i++)
        {
            using var page = pdf.GetPage(i);
            using var stream = new InMemoryRandomAccessStream();
            await page.RenderToStreamAsync(stream);
            var bytes = new byte[(int)stream.Size];
            using (var reader = new DataReader(stream.GetInputStreamAt(0)))
            {
                await reader.LoadAsync((uint)stream.Size);
                reader.ReadBytes(bytes);
            }
            var path = Path.Combine(outputDir, $"pdf_{stamp}_p{i + 1}.png");
            File.WriteAllBytes(path, bytes);
            pages.Add(path);
        }
        return pages;
    }
}
