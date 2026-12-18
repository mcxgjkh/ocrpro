using System.Text;

namespace OCRPro.Core.Services;

/// <summary>
/// Manages user data folders. Documents, cache, logs, backups are separate directories.
/// Clearing cache never touches Documents, and saves are atomic with a backup copy.
/// </summary>
public sealed class DocumentRepository
{
    private readonly string _root;

    public DocumentRepository(string root)
    {
        _root = root;
        Directory.CreateDirectory(DocumentsDir);
        Directory.CreateDirectory(CacheDir);
        Directory.CreateDirectory(LogsDir);
        Directory.CreateDirectory(BackupsDir);
    }

    public string DocumentsDir => Path.Combine(_root, "Documents");
    public string CacheDir => Path.Combine(_root, "Cache");
    public string LogsDir => Path.Combine(_root, "Logs");
    public string BackupsDir => Path.Combine(_root, "Backups");

    public IReadOnlyList<string> ListDocuments() =>
        Directory.GetFiles(DocumentsDir, "*.odm.json")
            .OrderByDescending(File.GetLastWriteTimeUtc)
            .ToList();

    public string SaveDocument(string name, string json)
    {
        var safeName = SanitizeFileName(name);
        if (!safeName.EndsWith(".odm.json", StringComparison.OrdinalIgnoreCase))
        {
            safeName += ".odm.json";
        }
        var target = Path.Combine(DocumentsDir, safeName);
        var temp = target + ".tmp";
        File.WriteAllText(temp, json, new UTF8Encoding(false));
        if (File.Exists(target))
        {
            var backup = Path.Combine(BackupsDir,
                $"{safeName}.{DateTime.UtcNow:yyyyMMddHHmmssfff}.bak");
            File.Copy(target, backup, overwrite: true);
        }
        File.Move(temp, target, overwrite: true);
        return target;
    }

    public string LoadDocument(string path) => File.ReadAllText(path, Encoding.UTF8);

    public long ClearCache()
    {
        long freed = 0;
        foreach (var file in Directory.GetFiles(CacheDir, "*", SearchOption.AllDirectories))
        {
            try
            {
                freed += new FileInfo(file).Length;
                File.Delete(file);
            }
            catch
            {
                // A locked cache file is skipped; cache is best-effort and never user data.
            }
        }
        return freed;
    }

    private static string SanitizeFileName(string name)
    {
        var invalid = Path.GetInvalidFileNameChars();
        var sb = new StringBuilder();
        foreach (var c in name)
        {
            sb.Append(invalid.Contains(c) ? '_' : c);
        }
        var result = sb.ToString().Trim();
        return string.IsNullOrEmpty(result) ? "note" : result;
    }
}
