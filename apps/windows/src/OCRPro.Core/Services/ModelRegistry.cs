using System.Text.Json;

namespace OCRPro.Core.Services;

/// <summary>
/// Loads ml/models/model_registry.json (shared with C++/Android/Python) into
/// ModelPackage records. Only license-checked models with registered files are
/// returned so unlicensed candidates can never be downloaded by the Windows app.
/// </summary>
public static class ModelRegistry
{
    public static IReadOnlyList<ModelPackage> LoadFromFile(string path)
    {
        using var doc = JsonDocument.Parse(File.ReadAllText(path));
        if (!doc.RootElement.TryGetProperty("models", out var models) || models.ValueKind != JsonValueKind.Array)
            return Array.Empty<ModelPackage>();
        var result = new List<ModelPackage>();
        foreach (var m in models.EnumerateArray())
        {
            if (!m.TryGetProperty("license_checked", out var lic) || lic.ValueKind != JsonValueKind.True) continue;
            if (!m.TryGetProperty("files", out var filesEl) || filesEl.ValueKind != JsonValueKind.Array) continue;
            var id = m.TryGetProperty("id", out var idEl) ? idEl.GetString() ?? "" : "";
            var version = m.TryGetProperty("version", out var vEl) ? vEl.GetString() ?? "" : "";
            var baseUrl = m.TryGetProperty("source_url", out var sEl) ? sEl.GetString() ?? "" : "";
            if (id.Length == 0 || version.Length == 0) continue;
            var files = new List<ModelFileSpec>();
            foreach (var f in filesEl.EnumerateArray())
            {
                var name = f.TryGetProperty("name", out var nEl) ? nEl.GetString() ?? "" : "";
                var sha = f.TryGetProperty("sha256", out var hEl) ? hEl.GetString() ?? "" : "";
                var size = f.TryGetProperty("size_bytes", out var bEl) && bEl.TryGetInt64(out var b) ? b : 0L;
                var url = f.TryGetProperty("url", out var uEl) ? uEl.GetString() : null;
                if (name.Length == 0 || sha.Length != 64) continue;
                files.Add(new ModelFileSpec(name, sha, size, url));
            }
            if (files.Count == 0) continue;
            result.Add(new ModelPackage(id, version, baseUrl, files));
        }
        return result;
    }

    public static ModelPackage? Find(IEnumerable<ModelPackage> packages, string id) =>
        packages.FirstOrDefault(p => string.Equals(p.Id, id, StringComparison.OrdinalIgnoreCase));
}
