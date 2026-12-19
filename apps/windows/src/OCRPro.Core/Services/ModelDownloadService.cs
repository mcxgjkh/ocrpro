using System.Net;
using System.Net.Http.Headers;
using System.Security.Cryptography;
using System.Text;

namespace OCRPro.Core.Services;

public sealed record ModelFileSpec(string Name, string Sha256, long SizeBytes, string? Url = null);

public sealed record ModelPackage(string Id, string Version, string BaseUrl, IReadOnlyList<ModelFileSpec> Files);

public sealed class ModelInstallResult
{
    public bool Success { get; init; }
    public string? Error { get; init; }
    public string? InstallDirectory { get; init; }
}

/// <summary>
/// Downloads model packages with resumable .part files, SHA-256 verification,
/// disk-space checks and version activation/rollback. No artificial storage cap.
/// </summary>
public sealed class ModelDownloadService
{
    private const long ReserveBytes = 64L * 1024 * 1024;
    private readonly HttpClient _http;
    private readonly string _root;

    public ModelDownloadService(string root, HttpClient? http = null)
    {
        _root = root;
        _http = http ?? new HttpClient { Timeout = TimeSpan.FromMinutes(30) };
        Directory.CreateDirectory(ModelsRoot);
    }

    private string ModelsRoot => Path.Combine(_root, "Models");
    public string ModelDirectory(string id, string version) => Path.Combine(ModelsRoot, id, version);

    public static string ComputeSha256(string path)
    {
        using var stream = File.OpenRead(path);
        using var sha = SHA256.Create();
        var hash = sha.ComputeHash(stream);
        var sb = new StringBuilder(hash.Length * 2);
        foreach (var b in hash) sb.Append(b.ToString("x2"));
        return sb.ToString();
    }

    public bool HasEnoughSpace(long requiredBytes)
    {
        try
        {
            var drive = new DriveInfo(Path.GetPathRoot(Path.GetFullPath(_root)) ?? "/");
            return drive.AvailableFreeSpace >= requiredBytes + ReserveBytes;
        }
        catch
        {
            // Non-Windows / unusual mount: do not block installation on unknown drive info.
            return true;
        }
    }

    public async Task<ModelInstallResult> DownloadAndInstallAsync(
        ModelPackage package, IProgress<double>? progress = null, CancellationToken ct = default)
    {
        var total = package.Files.Sum(f => f.SizeBytes);
        if (!HasEnoughSpace(total))
        {
            return new ModelInstallResult { Success = false, Error = "磁盘剩余空间不足（需预留 64MB 安全余量）。" };
        }
        var targetDir = ModelDirectory(package.Id, package.Version);
        Directory.CreateDirectory(targetDir);
        long done = 0;
        foreach (var file in package.Files)
        {
            ct.ThrowIfCancellationRequested();
            var finalPath = Path.Combine(targetDir, file.Name);
            var partPath = finalPath + ".part";
            var url = !string.IsNullOrEmpty(file.Url)
                ? file.Url
                : package.BaseUrl.TrimEnd('/') + "/" + Uri.EscapeDataString(file.Name);
            try
            {
                await DownloadFileAsync(url, partPath, progress, done, total, ct);
            }
            catch (Exception ex) when (ex is not OperationCanceledException)
            {
                return new ModelInstallResult { Success = false, Error = $"下载失败 {file.Name}: {ex.Message}" };
            }
            var actual = ComputeSha256(partPath);
            if (!string.Equals(actual, file.Sha256, StringComparison.OrdinalIgnoreCase))
            {
                TryDelete(partPath);
                return new ModelInstallResult { Success = false, Error = $"SHA-256 校验失败: {file.Name}" };
            }
            File.Move(partPath, finalPath, overwrite: true);
            done += file.SizeBytes;
        }
        Activate(package.Id, package.Version);
        progress?.Report(1.0);
        return new ModelInstallResult { Success = true, InstallDirectory = targetDir };
    }

    private async Task DownloadFileAsync(string url, string partPath, IProgress<double>? progress,
        long doneBefore, long total, CancellationToken ct)
    {
        var existing = File.Exists(partPath) ? new FileInfo(partPath).Length : 0L;
        using var request = new HttpRequestMessage(HttpMethod.Get, url);
        if (existing > 0) request.Headers.Range = new RangeHeaderValue(existing, null);
        using var response = await _http.SendAsync(request, HttpCompletionOption.ResponseHeadersRead, ct);
        if (response.StatusCode == HttpStatusCode.PartialContent)
        {
            // Resume: append.
        }
        else if (response.StatusCode == HttpStatusCode.OK)
        {
            existing = 0; // server ignored Range, restart cleanly
        }
        else
        {
            throw new HttpRequestException($"HTTP {(int)response.StatusCode}");
        }
        var mode = existing > 0 ? FileMode.Append : FileMode.Create;
        await using var input = await response.Content.ReadAsStreamAsync(ct);
        await using var output = new FileStream(partPath, mode, FileAccess.Write, FileShare.None);
        var buffer = new byte[81920];
        var readTotal = existing;
        int read;
        while ((read = await input.ReadAsync(buffer, ct)) > 0)
        {
            await output.WriteAsync(buffer.AsMemory(0, read), ct);
            readTotal += read;
            if (total > 0) progress?.Report((double)(doneBefore + readTotal) / total);
        }
    }

    public void Activate(string id, string version)
    {
        var dir = Path.Combine(ModelsRoot, id);
        Directory.CreateDirectory(dir);
        var currentFile = Path.Combine(dir, "CURRENT");
        if (File.Exists(currentFile))
        {
            var current = File.ReadAllText(currentFile).Trim();
            if (!string.IsNullOrEmpty(current) && current != version)
            {
                File.AppendAllText(Path.Combine(dir, "HISTORY"), current + Environment.NewLine);
            }
        }
        File.WriteAllText(currentFile, version + Environment.NewLine);
    }

    public bool Rollback(string id)
    {
        var dir = Path.Combine(ModelsRoot, id);
        var historyFile = Path.Combine(dir, "HISTORY");
        if (!File.Exists(historyFile)) return false;
        var history = File.ReadAllLines(historyFile).Where(l => !string.IsNullOrWhiteSpace(l)).ToList();
        if (history.Count == 0) return false;
        var previous = history[^1];
        history.RemoveAt(history.Count - 1);
        File.WriteAllLines(historyFile, history);
        File.WriteAllText(Path.Combine(dir, "CURRENT"), previous + Environment.NewLine);
        return true;
    }

    private static void TryDelete(string path)
    {
        try { if (File.Exists(path)) File.Delete(path); } catch { /* ignore */ }
    }
}
