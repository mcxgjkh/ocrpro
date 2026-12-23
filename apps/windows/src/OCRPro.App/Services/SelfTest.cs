using System.Diagnostics;
using System.Security.Cryptography;
using System.Text;
using System.Text.Json;
using OCRPro.Core.Models;
using OCRPro.Core.Native;
using OCRPro.Core.Services;

namespace OCRPro.App.Services;

/// <summary>
/// Stage 7 headless self-test for the Windows acceptance script:
/// OCRPro.App.exe --self-test &lt;out.json&gt; [--pdf file.pdf] [image files...]
/// Verifies native DLLs, bundled model hashes, runs OCR with general / zh / en models
/// and (optionally) extracts a PDF text layer, then writes a JSON report.
/// </summary>
public static class SelfTest
{
    private static readonly (string Id, string Version, string Det, string Rec)[] GeneralCandidates =
    {
        ("ppocrv6-tiny-onnx", "3.10.0", "PP-OCRv6_det_tiny.onnx", "PP-OCRv6_rec_tiny.onnx"),
        ("ppocrv6-small-onnx", "3.10.0", "PP-OCRv6_det_small.onnx", "PP-OCRv6_rec_small.onnx"),
        ("ppocrv5-mobile-onnx", "3.10.0", "ch_PP-OCRv5_det_mobile.onnx", "ch_PP-OCRv5_rec_mobile.onnx"),
    };

    private static readonly (string Mode, string Id, string Version, string RecSha, string DataSha)[] Handwriting =
    {
        ("zh", "stage4-hwdb2all-svtrlite", "0.2.1",
            "d86634cce0bc1b883a72312fcdce1dcd9682378132309e2f5371cd23bab12cff",
            "55d35354f4a6c02847693a5ec9db0e692f33503d997aa542780e2325dcf1a328"),
        ("en", "stage5-iam-en-svtrlite", "0.1.0",
            "f813a343c09c896222aa1245c2eb03296215ea432924764c4b0ba770d9d6b8fb",
            "68edb17c5c059646f0c86663cc07583f7cd2a5dd6660a583e07df3ae9e46d7df"),
    };

    public static int Run(string[] args, int start)
    {
        if (args.Length <= start)
        {
            return 2;
        }
        var outPath = CleanArg(args[start]);
        if (string.IsNullOrWhiteSpace(outPath))
        {
            outPath = Path.Combine(AppContext.BaseDirectory, "self_test_result.json");
        }
        string? pdfPath = null;
        var images = new List<string>();
        for (var i = start + 1; i < args.Length; i++)
        {
            var raw = CleanArg(args[i]);
            if (raw == "--pdf" && i + 1 < args.Length)
            {
                pdfPath = CleanArg(args[++i]);
            }
            else if (File.Exists(raw))
            {
                images.Add(raw);
            }
        }

        var report = new Dictionary<string, object?>
        {
            ["timestamp"] = DateTimeOffset.Now.ToString("O"),
            ["exe"] = Environment.ProcessPath,
            ["base_dir"] = AppContext.BaseDirectory,
            ["os"] = Environment.OSVersion.VersionString,
            ["runtime"] = Environment.Version.ToString(),
            ["dlls"] = CheckDlls(),
            ["native_version"] = ReadNativeVersion(),
            ["models"] = CheckModels(out var general, out var recs),
            ["ocr"] = RunOcr(images, general, recs),
            ["pdf"] = RunPdf(pdfPath),
        };
        try
        {
            var dir = Path.GetDirectoryName(outPath);
            if (!string.IsNullOrEmpty(dir)) Directory.CreateDirectory(dir);
            File.WriteAllText(outPath, JsonSerializer.Serialize(report, new JsonSerializerOptions
            {
                WriteIndented = true,
                Encoder = System.Text.Encodings.Web.JavaScriptEncoder.UnsafeRelaxedJsonEscaping,
            }), new UTF8Encoding(false));
        }
        catch
        {
            try
            {
                var fallback = Path.Combine(AppContext.BaseDirectory, "self_test_result.json");
                File.WriteAllText(fallback, JsonSerializer.Serialize(report), new UTF8Encoding(false));
                return 4;
            }
            catch
            {
                return 3;
            }
        }
        return 0;
    }

    /// <summary>Strips stray quotes/spaces left by shell argument passing.</summary>
    private static string CleanArg(string value) => value.Trim().Trim('"').Trim();

    private static Dictionary<string, bool> CheckDlls()
    {
        var dir = AppContext.BaseDirectory;
        var result = new Dictionary<string, bool>();
        foreach (var name in new[]
                 {
                     "OCRPro.App.exe", "ocrpro.dll", "libz.dll", "onnxruntime.dll",
                     "vcruntime140.dll", "msvcp140.dll", "Microsoft.WindowsAppRuntime.dll",
                 })
        {
            result[name] = File.Exists(Path.Combine(dir, name));
        }
        return result;
    }

    private static string ReadNativeVersion()
    {
        try
        {
            var ptr = NativeMethods.ocrpro_version();
            return ptr == IntPtr.Zero ? "" : System.Runtime.InteropServices.Marshal.PtrToStringUTF8(ptr) ?? "";
        }
        catch (Exception ex)
        {
            return "ERROR: " + ex.Message;
        }
    }

    private static (string Det, string Rec)? FindGeneral(out string source)
    {
        var roots = new[]
        {
            Path.Combine(AppContext.BaseDirectory, "Assets", "BundledModels", "General"),
            Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.LocalApplicationData),
                "OCRProData", "Models", "General"),
        };
        foreach (var root in roots)
        {
            foreach (var c in GeneralCandidates)
            {
                var dir = Path.Combine(root, c.Id, c.Version);
                var det = Path.Combine(dir, c.Det);
                var rec = Path.Combine(dir, c.Rec);
                if (File.Exists(det) && File.Exists(rec))
                {
                    source = "General/" + c.Id + "/" + c.Version;
                    return (det, rec);
                }
            }
        }
        source = "";
        return null;
    }

    private static string? FindHandwritingRec(string id, string version, out string source)
    {
        var roots = new[]
        {
            Path.Combine(AppContext.BaseDirectory, "Assets", "BundledModels", "Custom"),
            Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.LocalApplicationData),
                "OCRProData", "Models", "Custom"),
        };
        foreach (var root in roots)
        {
            var dir = Path.Combine(root, id, version);
            var rec = Path.Combine(dir, "rec.onnx");
            if (File.Exists(rec) && File.Exists(rec + ".data"))
            {
                source = "Custom/" + id + "/" + version;
                return rec;
            }
        }
        source = "";
        return null;
    }

    private static string Sha256(string path)
    {
        using var stream = File.OpenRead(path);
        using var sha = SHA256.Create();
        return Convert.ToHexString(sha.ComputeHash(stream)).ToLowerInvariant();
    }

    private static Dictionary<string, object?> CheckModels(
        out (string Det, string Rec)? general, out Dictionary<string, string?> recs)
    {
        var models = new Dictionary<string, object?>();
        var generalInfo = FindGeneral(out var generalSource);
        general = generalInfo;
        models["general"] = new Dictionary<string, object?>
        {
            ["found"] = generalInfo is not null,
            ["source"] = generalSource,
        };
        recs = new Dictionary<string, string?>();
        var handInfo = new Dictionary<string, object?>();
        foreach (var h in Handwriting)
        {
            var rec = FindHandwritingRec(h.Id, h.Version, out var source);
            recs[h.Mode] = rec;
            var recSha = rec is null ? "" : Sha256(rec);
            var dataSha = rec is null ? "" : Sha256(rec + ".data");
            handInfo[h.Mode] = new Dictionary<string, object?>
            {
                ["found"] = rec is not null,
                ["source"] = source,
                ["rec_sha256"] = recSha,
                ["data_sha256"] = dataSha,
                ["rec_sha256_ok"] = string.Equals(recSha, h.RecSha, StringComparison.OrdinalIgnoreCase),
                ["data_sha256_ok"] = string.Equals(dataSha, h.DataSha, StringComparison.OrdinalIgnoreCase),
            };
        }
        models["handwriting"] = handInfo;
        return models;
    }

    private static List<Dictionary<string, object?>> RunOcr(
        List<string> images, (string Det, string Rec)? general, Dictionary<string, string?> recs)
    {
        var results = new List<Dictionary<string, object?>>();
        if (general is null) return results;
        foreach (var image in images)
        {
            var perImage = new Dictionary<string, object?>
            {
                ["image"] = image,
                ["file"] = Path.GetFileName(image),
                ["modes"] = new Dictionary<string, object?>(),
            };
            var modes = new List<(string Name, string Rec)>
            {
                ("general", general.Value.Rec),
            };
            foreach (var kv in recs)
            {
                if (kv.Value is not null) modes.Add((kv.Key, kv.Value));
            }
            foreach (var (name, rec) in modes)
            {
                var entry = new Dictionary<string, object?>();
                var sw = Stopwatch.StartNew();
                try
                {
                    using var engine = OcrEngineService.CreateOnnx(general.Value.Det, rec, 2);
                    using var doc = engine.ProcessImages(new[] { image }, "self-test " + name);
                    var json = doc.ToJson();
                    var model = OdmJson.Parse(json);
                    var nodes = model.Pages.SelectMany(p => p.OcrResults).ToList();
                    sw.Stop();
                    entry["ok"] = true;
                    entry["elapsed_ms"] = sw.ElapsedMilliseconds;
                    entry["pages"] = model.Pages.Count;
                    entry["nodes"] = nodes.Count;
                    entry["sample_text"] = string.Join(" | ", nodes.Take(3).Select(n => n.Text)).Length > 300
                        ? string.Join(" | ", nodes.Take(3).Select(n => n.Text))[..300]
                        : string.Join(" | ", nodes.Take(3).Select(n => n.Text));
                }
                catch (Exception ex)
                {
                    sw.Stop();
                    entry["ok"] = false;
                    entry["elapsed_ms"] = sw.ElapsedMilliseconds;
                    entry["error"] = ex.Message;
                }
                ((Dictionary<string, object?>)perImage["modes"]!)[name] = entry;
            }
            results.Add(perImage);
        }
        return results;
    }

    private static Dictionary<string, object?> RunPdf(string? pdfPath)
    {
        if (string.IsNullOrEmpty(pdfPath)) return new Dictionary<string, object?> { ["tested"] = false };
        try
        {
            var sw = Stopwatch.StartNew();
            var text = PdfTextLayerService.TryExtract(pdfPath);
            sw.Stop();
            return new Dictionary<string, object?>
            {
                ["tested"] = true,
                ["file"] = Path.GetFileName(pdfPath),
                ["ok"] = true,
                ["elapsed_ms"] = sw.ElapsedMilliseconds,
                ["has_text_layer"] = !string.IsNullOrWhiteSpace(text),
                ["text_length"] = text?.Length ?? 0,
                ["sample"] = text is null ? "" : (text.Length > 200 ? text[..200] : text),
            };
        }
        catch (Exception ex)
        {
            return new Dictionary<string, object?>
            {
                ["tested"] = true,
                ["file"] = Path.GetFileName(pdfPath),
                ["ok"] = false,
                ["error"] = ex.Message,
            };
        }
    }
}
