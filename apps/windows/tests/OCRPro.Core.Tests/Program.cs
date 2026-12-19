using System.Net;
using System.Security.Cryptography;
using System.Text;
using OCRPro.Core.Models;
using OCRPro.Core.Native;
using OCRPro.Core.Services;

int failures = 0;
void Check(bool condition, string message)
{
    if (!condition)
    {
        failures++;
        Console.WriteLine("  FAIL: " + message);
    }
}

void Run(string name, Action action)
{
    Console.WriteLine("[ RUN  ] " + name);
    var before = failures;
    try { action(); }
    catch (Exception ex)
    {
        failures++;
        Console.WriteLine("  EXCEPTION: " + ex);
    }
    Console.WriteLine((failures == before ? "[  OK  ] " : "[ FAIL ] ") + name);
}

const string SampleJson = @"{
  ""odm_version"": ""1.0.0"",
  ""metadata"": { ""title"": ""Windows 测试"" },
  ""pages"": [{
    ""index"": 0, ""width"": 600, ""height"": 800,
    ""layout_blocks"": [
      {""id"":""b1"",""type"":""paragraph"",""bbox"":{""x"":50,""y"":50,""w"":400,""h"":30},""node_ids"":[""n1""]}
    ],
    ""ocr_results"": [{
      ""id"":""n1"",""original_text"":""原始文本"",""text"":""原始文本"",""confidence"":0.5,
      ""confidence_level"":""low"",""kind"":""zh"",""bbox"":{""x"":50,""y"":50,""w"":400,""h"":30},
      ""block_id"":""b1"",""needs_review"":true
    }]
  }],
  ""confidence_info"": { ""review_count"": 1 }
}";

Run("native_library_and_document_editing", () =>
{
    Check(!string.IsNullOrEmpty(NativeMethods.Version), "version must be non-empty");
    using var service = OcrDocumentService.FromJson(SampleJson);
    Check(service.PageCount == 1, "page count");
    Check(service.ReviewCount == 1, "review count");
    Check(service.ApplyEdit(0, "n1", "编辑后的文字"), "apply edit");
    Check(service.ReviewCount == 0, "review cleared after edit");
    var json = service.ToJson();
    Check(json.Contains("编辑后的文字"), "edited text in json");
    Check(json.Contains("原始文本"), "original text preserved");
    Check(service.Undo(), "undo");
    Check(service.ReviewCount == 1, "review restored after undo");
    Check(service.Confirm(0, "n1"), "confirm");
    Check(service.ReviewCount == 0, "review cleared after confirm");
});

Run("native_export_docx_and_pdf", () =>
{
    using var service = OcrDocumentService.FromJson(SampleJson);
    var docx = Path.Combine(Path.GetTempPath(), "ocrpro_win_test.docx");
    var pdf = Path.Combine(Path.GetTempPath(), "ocrpro_win_test.pdf");
    service.ExportDocx(docx);
    service.ExportPdf(pdf);
    Check(File.Exists(docx) && new FileInfo(docx).Length > 1000, "docx written");
    Check(File.Exists(pdf) && new FileInfo(pdf).Length > 500, "pdf written");
    var header = File.ReadAllBytes(pdf).Take(5).ToArray();
    Check(Encoding.ASCII.GetString(header) == "%PDF-", "pdf header");
    File.Delete(docx);
    File.Delete(pdf);
});

Run("document_redo_and_batch_confirm", () =>
{
    using var service = OcrDocumentService.FromJson(SampleJson);
    var before = service.ReviewCount;
    Check(before >= 0, "review count readable");
    service.ApplyEdit(0, "n1", "编辑后的文本");
    Check(service.Undo(), "undo applied");
    Check(service.Redo(), "redo applied");
    var json = service.ToJson();
    Check(json.Contains("编辑后的文本"), "redo restored the edit");
    Check(!service.Redo(), "redo stack empty after redo");
    var confirmed = service.ConfirmAllReview();
    Check(confirmed >= 0, "batch confirm returns a count");
    Check(service.ReviewCount == 0, "no review nodes left after batch confirm");
});

Run("pdf_text_layer_extract_and_build_document", () =>
{
    using var service = OcrDocumentService.FromJson(SampleJson);
    var pdf = Path.Combine(Path.GetTempPath(), "ocrpro_win_pdftext_" + Guid.NewGuid().ToString("N") + ".pdf");
    try
    {
        service.ExportPdf(pdf);
        var native = PdfTextLayerService.TryExtract(pdf);
        Check(!string.IsNullOrWhiteSpace(native), "native text layer extracted");
        Check(native!.Contains("原始文本"), "extracted text present");
        var built = TextLayerDocumentBuilder.Build("pdf text", native, "unit.pdf");
        using var imported = OcrDocumentService.FromJson(built);
        Check(imported.PageCount == 1, "text-layer page count");
        Check(imported.ToJson().Contains("原始文本"), "text-layer document contains text");
        Check(PdfTextLayerService.TryExtract(Path.Combine(Path.GetTempPath(), "missing_" + Guid.NewGuid().ToString("N") + ".pdf")) is null,
            "missing pdf returns null");
    }
    finally
    {
        if (File.Exists(pdf)) File.Delete(pdf);
    }
});

Run("odm_model_roundtrip", () =>
{
    var doc = OdmJson.Parse(SampleJson);
    Check(doc.Pages.Count == 1, "page parsed");
    Check(doc.Pages[0].OcrResults[0].Text == "原始文本", "node text");
    var serialized = OdmJson.Serialize(doc);
    Check(serialized.Contains("原始文本"), "serialized text");
    Check(serialized.Contains("odm_version"), "serialized version");
});

Run("document_repository_atomic_save_and_cache", () =>
{
    var root = Path.Combine(Path.GetTempPath(), "ocrpro_repo_" + Guid.NewGuid().ToString("N"));
    try
    {
        var repo = new DocumentRepository(root);
        var path1 = repo.SaveDocument("测试笔记", "{\"v\":1}");
        Check(File.Exists(path1), "first save");
        Directory.CreateDirectory(repo.CacheDir);
        File.WriteAllText(Path.Combine(repo.CacheDir, "tmp.bin"), "cache");
        var path2 = repo.SaveDocument("测试笔记", "{\"v\":2}");
        Check(File.ReadAllText(path2).Contains("\"v\":2"), "second save");
        Check(Directory.GetFiles(repo.BackupsDir, "*.bak").Length == 1, "backup created");
        var freed = repo.ClearCache();
        Check(freed > 0, "cache freed");
        Check(File.Exists(path2), "document survives cache clear");
        Check(repo.LoadDocument(path2).Contains("\"v\":2"), "load after cache clear");
    }
    finally
    {
        if (Directory.Exists(root)) Directory.Delete(root, true);
    }
});

Run("model_download_verify_and_resume", () =>
{
    var payload = Encoding.UTF8.GetBytes("fake model weights content for download test");
    string sha;
    using (var sha256 = SHA256.Create())
    {
        sha = string.Concat(sha256.ComputeHash(payload).Select(b => b.ToString("x2")));
    }
    var handler = new FakeHandler(payload);
    var root = Path.Combine(Path.GetTempPath(), "ocrpro_models_" + Guid.NewGuid().ToString("N"));
    try
    {
        var service = new ModelDownloadService(root, new HttpClient(handler));
        var package = new ModelPackage("test-model", "1.0.0", "https://models.example.invalid/pkg",
            new[] { new ModelFileSpec("model.bin", sha, payload.Length) });
        var result = service.DownloadAndInstallAsync(package).GetAwaiter().GetResult();
        Check(result.Success, "download success: " + (result.Error ?? ""));
        var installed = Path.Combine(service.ModelDirectory("test-model", "1.0.0"), "model.bin");
        Check(File.Exists(installed), "model installed");
        Check(ModelDownloadService.ComputeSha256(installed) == sha, "sha matches");
        Check(File.Exists(Path.Combine(root, "Models", "test-model", "CURRENT")), "current set");

        // Resume case: a .part file with half the bytes exists; server honours Range.
        var package2 = package with { Version = "2.0.0" };
        var dir2 = service.ModelDirectory("test-model", "2.0.0");
        Directory.CreateDirectory(dir2);
        File.WriteAllBytes(Path.Combine(dir2, "model.bin.part"), payload.Take(10).ToArray());
        var resumed = service.DownloadAndInstallAsync(package2).GetAwaiter().GetResult();
        Check(resumed.Success, "resume success: " + (resumed.Error ?? ""));
        Check(handler.RangeRequests >= 1, "range request sent");

        // Wrong hash must fail and leave no final file.
        var badPackage = new ModelPackage("bad-model", "1.0.0", "https://models.example.invalid/pkg",
            new[] { new ModelFileSpec("bad.bin", new string('0', 64), payload.Length) });
        var bad = service.DownloadAndInstallAsync(badPackage).GetAwaiter().GetResult();
        Check(!bad.Success, "bad hash rejected");
        Check(!File.Exists(Path.Combine(service.ModelDirectory("bad-model", "1.0.0"), "bad.bin")),
            "no unverified file installed");
        Check(service.Rollback("test-model"), "rollback ok");
        Check(File.ReadAllText(Path.Combine(root, "Models", "test-model", "CURRENT")).Trim() == "1.0.0",
            "rolled back to 1.0.0");
    }
    finally
    {
        if (Directory.Exists(root)) Directory.Delete(root, true);
    }
});

Run("model_registry_loads_verified_packages", () =>
{
    var registryPath = Path.Combine("ml", "models", "model_registry.json");
    Check(File.Exists(registryPath), "registry file exists");
    var packages = ModelRegistry.LoadFromFile(registryPath);
    Check(packages.All(p => p.Files.Count > 0), "only packages with files");
    var tiny = ModelRegistry.Find(packages, "ppocrv6-tiny-onnx");
    Check(tiny is not null, "v6 tiny present");
    Check(tiny!.Files.Count == 2, "v6 tiny has det+rec");
    Check(tiny.Files.All(f => f.Url is not null && f.Url.StartsWith("https://")), "direct URLs parsed");
    Check(ModelRegistry.Find(packages, "handwriting-zh-specialized") is null, "unlicensed candidate excluded");
    Check(ModelRegistry.Find(packages, "rapid-latex-ocr-onnx") is not null, "formula model licensed");
});

Run("model_download_uses_per_file_url", () =>
{
    var payload = Encoding.UTF8.GetBytes("direct url model payload");
    string sha;
    using (var sha256 = SHA256.Create())
        sha = string.Concat(sha256.ComputeHash(payload).Select(b => b.ToString("x2")));
    var handler = new FakeHandler(payload);
    var root = Path.Combine(Path.GetTempPath(), "ocrpro_models_url_" + Guid.NewGuid().ToString("N"));
    try
    {
        var service = new ModelDownloadService(root, new HttpClient(handler));
        var package = new ModelPackage("direct-model", "3.10.0", "https://example.invalid/ignored",
            new[] { new ModelFileSpec("det.onnx", sha, payload.Length, "https://cdn.example.invalid/pkg/det.onnx") });
        var result = service.DownloadAndInstallAsync(package).GetAwaiter().GetResult();
        Check(result.Success, "direct url download success: " + (result.Error ?? ""));
        Check(handler.LastRequestUri == "https://cdn.example.invalid/pkg/det.onnx", "per-file URL used");
        Check(File.Exists(Path.Combine(service.ModelDirectory("direct-model", "3.10.0"), "det.onnx")), "file installed");
    }
    finally
    {
        if (Directory.Exists(root)) Directory.Delete(root, true);
    }
});

Run("native_onnx_engine_end_to_end_when_models_available", () =>
{
    var det = Environment.GetEnvironmentVariable("OCRPRO_TEST_DET_MODEL");
    var rec = Environment.GetEnvironmentVariable("OCRPRO_TEST_REC_MODEL");
    if (string.IsNullOrEmpty(det) || string.IsNullOrEmpty(rec)) return; // env-gated optional
    using var engine = OcrEngineService.CreateOnnx(det, rec, 1);
    using var doc = engine.ProcessImages(
        new[] { Path.Combine("testdata", "original", "english", "en_notes_01.png") }, "net native ocr");
    Check(doc.PageCount == 1, "native ocr page count");
    var json = doc.ToJson(0);
    Check(json.Contains("ocr_results"), "native ocr nodes present");
    Check(json.Contains("Newton") || json.Contains("Force"), "native ocr recognized text");
});

Run("formula_recognizer_rejects_missing_model_dir", () =>
{
    var threw = false;
    try
    {
        using var _ = new FormulaRecognizerService(Path.Combine("does", "not", "exist"));
    }
    catch (InvalidOperationException)
    {
        threw = true;
    }
    Check(threw, "missing formula model dir must fail explicitly");
});

Run("formula_recognizer_applies_to_formula_block_when_models_available", () =>
{
    var dir = Environment.GetEnvironmentVariable("OCRPRO_TEST_FORMULA_DIR");
    var image = Path.Combine("testdata", "original", "formula", "formula_notes_01.png");
    if (string.IsNullOrEmpty(dir) || !File.Exists(image)) return; // env-gated optional
    using var recognizer = new FormulaRecognizerService(dir);
    var docJson =
        "{\"odm_version\":\"1.1.0\",\"metadata\":{\"title\":\"formula\"},\"pages\":[{\"index\":0," +
        "\"original_image\":\"" + image.Replace("\\", "/") + "\",\"width\":900,\"height\":620," +
        "\"layout_blocks\":[{\"id\":\"f1\",\"type\":\"formula\",\"bbox\":{\"x\":0,\"y\":0,\"w\":900,\"h\":620}}]," +
        "\"ocr_results\":[]}]}";
    using var doc = OcrDocumentService.FromJson(docJson);
    var counts = doc.ApplyFormulas(recognizer);
    Check(counts.Candidates == 1, "formula candidates");
    Check(counts.Recognized == 1, "formula recognized");
    Check(counts.Failed == 0, "formula failed");
    var json = doc.ToJson(0);
    Check(json.Contains("formula_latex"), "formula_latex present");
    Check(json.Contains("\\begin{array}"), "formula latex content");
});

Console.WriteLine(failures == 0 ? "\nAll Windows core tests passed." : $"\n{failures} check(s) failed.");
return failures == 0 ? 0 : 1;

sealed class FakeHandler : HttpMessageHandler
{
    private readonly byte[] _payload;
    public int RangeRequests { get; private set; }
    public string? LastRequestUri { get; private set; }

    public FakeHandler(byte[] payload) => _payload = payload;

    protected override Task<HttpResponseMessage> SendAsync(HttpRequestMessage request, CancellationToken cancellationToken)
    {
        LastRequestUri = request.RequestUri?.ToString();
        var range = request.Headers.Range;
        if (range is not null && range.Ranges.Count > 0 && range.Ranges.First().From is long from)
        {
            RangeRequests++;
            var slice = _payload.Skip((int)from).ToArray();
            var response = new HttpResponseMessage(HttpStatusCode.PartialContent)
            {
                Content = new ByteArrayContent(slice),
            };
            return Task.FromResult(response);
        }
        return Task.FromResult(new HttpResponseMessage(HttpStatusCode.OK)
        {
            Content = new ByteArrayContent(_payload),
        });
    }
}
