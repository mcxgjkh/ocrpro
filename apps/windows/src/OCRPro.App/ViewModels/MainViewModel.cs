using System.Collections.ObjectModel;
using System.ComponentModel;
using System.Runtime.CompilerServices;
using OCRPro.Core.Models;
using OCRPro.Core.Native;
using OCRPro.Core.Services;

namespace OCRPro.App.ViewModels;

public sealed class MainViewModel : INotifyPropertyChanged
{
    private readonly DocumentRepository _repository;
    private OcrDocumentService? _service;
    private string? _currentDocumentPath;
    private string _title = "OCR Pro";
    private string _status = "就绪";
    private string _rawJson = "";
    private string _currentPageImagePath = "";
    private double _pageWidth = 1.0;
    private double _pageHeight = 1.0;
    private int _previewPageIndex;

    public MainViewModel()
    {
        var root = Path.Combine(
            Environment.GetFolderPath(Environment.SpecialFolder.LocalApplicationData), "OCRProData");
        _repository = new DocumentRepository(root);
        RefreshDocuments();
    }

    public ObservableCollection<string> Documents { get; } = new();
    public ObservableCollection<NodeItem> Nodes { get; } = new();

    public string Title { get => _title; private set { _title = value; OnPropertyChanged(); } }
    public string Status { get => _status; private set { _status = value; OnPropertyChanged(); } }
    public string StorageRoot => _repository.DocumentsDir;
    public string CurrentPageImagePath
    {
        get => _currentPageImagePath;
        private set { _currentPageImagePath = value; OnPropertyChanged(); OnPropertyChanged(nameof(HasPreview)); }
    }
    public double PageWidth { get => _pageWidth; private set { _pageWidth = Math.Max(1.0, value); OnPropertyChanged(); } }
    public double PageHeight { get => _pageHeight; private set { _pageHeight = Math.Max(1.0, value); OnPropertyChanged(); } }
    public int PreviewPageIndex => _previewPageIndex;
    public bool HasPreview => !string.IsNullOrEmpty(CurrentPageImagePath) && File.Exists(CurrentPageImagePath);

    public void RefreshDocuments()
    {
        Documents.Clear();
        foreach (var path in _repository.ListDocuments()) Documents.Add(path);
    }

    public void OpenDocument(string path)
    {
        var json = _repository.LoadDocument(path);
        LoadJson(json, path);
    }

    public void LoadJson(string json, string? path = null)
    {
        _service?.Dispose();
        _service = OcrDocumentService.FromJson(json);
        _currentDocumentPath = path;
        _rawJson = _service.ToJson();
        var model = OdmJson.Parse(_rawJson);
        Title = string.IsNullOrWhiteSpace(model.Metadata.Title) ? "未命名笔记" : model.Metadata.Title;
        Nodes.Clear();
        foreach (var node in model.Pages.SelectMany(p => p.OcrResults)) Nodes.Add(new NodeItem(node));
        UpdatePreviewForPage(model.Pages.Count > 0 ? model.Pages[0].Index : 0);
        Status = $"已加载 {model.Pages.Count} 页，{Nodes.Count} 个文本区域";
    }

    public void ApplyEdit(NodeItem item, string newText)
    {
        if (_service is null || item.Text == newText) return;
        if (_service.ApplyEdit(item.PageIndex, item.Id, newText))
        {
            IsDirty = true;
            item.Text = newText;
            item.Confirmed = true;
            item.NeedsReview = false;
            Status = "已修改；原始识别文本仍保留";
        }
        else
        {
            Status = "修改失败: " + NativeMethods.LastError;
        }
    }

    public void Confirm(NodeItem item)
    {
        if (_service is null) return;
        if (_service.Confirm(item.PageIndex, item.Id))
        {
            IsDirty = true;
            item.Confirmed = true;
            item.NeedsReview = false;
            Status = "已确认";
        }
    }

    /// <summary>Refreshes the bound node list from the native document.</summary>
    private void ReloadFromService()
    {
        if (_service is null) return;
        var model = OdmJson.Parse(_service.ToJson());
        var byId = model.Pages.SelectMany(p => p.OcrResults).ToDictionary(n => (n.PageIndex, n.Id));
        foreach (var item in Nodes)
        {
            if (byId.TryGetValue((item.PageIndex, item.Id), out var node))
            {
                item.Text = node.Text;
                item.NeedsReview = node.NeedsReview;
                item.Confirmed = node.Confirmed;
            }
        }
    }

    public void Redo()
    {
        if (_service is null) return;
        if (_service.Redo())
        {
            ReloadFromService();
            Report("已重做");
        }
    }

    /// <summary>Batch-confirms every low-confidence node (plan 10.2).</summary>
    public void ConfirmAllReview()
    {
        if (_service is null) return;
        var count = _service.ConfirmAllReview();
        ReloadFromService();
        Report($"已批量确认 {count} 处低置信度文字");
    }

    public void Undo()
    {
        if (_service is null) return;
        if (_service.Undo())
        {
            var json = _service.ToJson();
            var model = OdmJson.Parse(json);
            var byId = model.Pages.SelectMany(p => p.OcrResults).ToDictionary(n => (n.PageIndex, n.Id));
            foreach (var item in Nodes)
            {
                if (byId.TryGetValue((item.PageIndex, item.Id), out var node))
                {
                    item.Text = node.Text;
                    item.NeedsReview = node.NeedsReview;
                    item.Confirmed = node.Confirmed;
                }
            }
            Status = "已撤销上一步";
        }
        else
        {
            Status = "没有可撤销的操作";
        }
    }

    /// <summary>True when there are unsaved edits; the window runs a 30 s autosave timer.</summary>
    public bool IsDirty { get; private set; }

    public void MarkDirty() => IsDirty = true;

    public void Save()
    {
        if (_service is null) return;
        var json = _service.ToJson();
        _rawJson = json;
        var name = _currentDocumentPath is null ? Title : Path.GetFileName(_currentDocumentPath);
        _currentDocumentPath = _repository.SaveDocument(name, json);
        IsDirty = false;
        RefreshDocuments();
        Status = "已保存: " + _currentDocumentPath;
    }

    public NodeItem? SelectedNode { get; private set; }

    public void SelectNode(NodeItem? item)
    {
        if (item is null || _service is null) return;
        UpdatePreviewForPage(item.PageIndex);
        SelectedNode = item;
        Status = $"第 {item.PageIndex + 1} 页 · 坐标 ({item.X:0}, {item.Y:0}, {item.Width:0}x{item.Height:0})";
    }

    private void UpdatePreviewForPage(int pageIndex)
    {
        if (_service is null) return;
        try
        {
            var model = OdmJson.Parse(_service.ToJson());
            var page = model.Pages.FirstOrDefault(p => p.Index == pageIndex) ?? model.Pages.FirstOrDefault();
            if (page is null) return;
            _previewPageIndex = page.Index;
            PageWidth = page.Width;
            PageHeight = page.Height;
            CurrentPageImagePath = File.Exists(page.OriginalImage) ? page.OriginalImage : "";
        }
        catch
        {
            // Preview is optional; recognition/editing still work without it.
        }
    }

    /// <summary>
    /// Windows quality-first order based on the user-provided real-sample baseline
    /// (v6 small CER 0.222, v6 medium 0.228, v5 server 0.242, v6 tiny 0.261, v5 mobile 0.280, v4 0.475).
    /// </summary>
    private static readonly (string Id, string Version, string Det, string Rec)[] ModelCandidates =
    {
        ("ppocrv6-small-onnx", "3.10.0", "PP-OCRv6_det_small.onnx", "PP-OCRv6_rec_small.onnx"),
        ("ppocrv6-medium-onnx", "3.10.0", "PP-OCRv6_det_medium.onnx", "PP-OCRv6_rec_medium.onnx"),
        ("ppocrv5-server-onnx", "3.10.0", "ch_PP-OCRv5_det_server.onnx", "ch_PP-OCRv5_rec_server.onnx"),
        ("ppocrv6-tiny-onnx", "3.10.0", "PP-OCRv6_det_tiny.onnx", "PP-OCRv6_rec_tiny.onnx"),
        ("ppocrv5-mobile-onnx", "3.10.0", "ch_PP-OCRv5_det_mobile.onnx", "ch_PP-OCRv5_rec_mobile.onnx"),
        ("rapidocr-ppocrv4-onnx", "1.4.4", "ch_PP-OCRv4_det_infer.onnx", "ch_PP-OCRv4_rec_infer.onnx"),
    };

    private static (string Det, string Rec)? FindInstalledModel()
    {
        var modelsRoot = Path.Combine(
            Environment.GetFolderPath(Environment.SpecialFolder.LocalApplicationData),
            "OCRProData", "Models", "General");
        foreach (var candidate in ModelCandidates)
        {
            var dir = Path.Combine(modelsRoot, candidate.Id, candidate.Version);
            var det = Path.Combine(dir, candidate.Det);
            var rec = Path.Combine(dir, candidate.Rec);
            if (File.Exists(det) && File.Exists(rec)) return (det, rec);
        }
        return null;
    }

    /// <summary>Imports a digital PDF through its native text layer (fast path, no OCR).</summary>
    public void ImportPdfText(string nativeText, string sourceName)
    {
        try
        {
            var json = TextLayerDocumentBuilder.Build("OCR Pro PDF", nativeText, sourceName);
            LoadJson(json, null);
            Save();
            Report($"PDF 文字层导入完成：{Nodes.Count} 页（未做版面重建）");
        }
        catch (Exception ex)
        {
            Report("PDF 文字层导入失败: " + ex.Message);
        }
    }

    public void RecognizeImage(string imagePath) => RecognizeImages(new[] { imagePath }, "OCR Pro");

    /// <summary>Recognizes one or more page images into a new multi-page ODM and saves it.</summary>
    public void RecognizeImages(IReadOnlyList<string> imagePaths, string title = "OCR Pro PDF")
    {
        if (imagePaths.Count == 0)
        {
            Report("没有可识别的页面图片。");
            return;
        }
        var model = FindInstalledModel();
        if (model is null)
        {
            Report("尚未安装 OCR 模型（PP-OCRv6 tiny 等），请先用 tools/fetch_models.py 下载并校验。");
            return;
        }
        try
        {
            using var engine = OcrEngineService.CreateOnnx(model.Value.Det, model.Value.Rec, 2);
            using var document = engine.ProcessImages(imagePaths, title);
            LoadJson(document.ToJson(), null);
            Save();
            Report($"识别完成：{imagePaths.Count} 页，{Nodes.Count} 个文本区域");
        }
        catch (Exception ex)
        {
            Report("识别失败: " + ex.Message);
        }
    }

    public void ExportDocx(string path, bool preserveLayout, bool includeReview)
    {
        if (_service is null) return;
        try
        {
            _service.ExportDocx(path, preserveLayout, includeReview);
            Status = "已导出 DOCX: " + path;
        }
        catch (Exception ex)
        {
            Status = ex.Message;
        }
    }

    public void ExportPdf(string path, IEnumerable<string>? pageImages = null)
    {
        if (_service is null) return;
        try
        {
            _service.ExportPdf(path, pageImages);
            Status = "已导出 PDF: " + path;
        }
        catch (Exception ex)
        {
            Status = ex.Message;
        }
    }

    public void Report(string message) => Status = message;

    public void ClearCache()
    {
        var freed = _repository.ClearCache();
        Status = $"已清理缓存 {freed / 1024} KB（原稿与文档不受影响）";
    }

    public event PropertyChangedEventHandler? PropertyChanged;
    private void OnPropertyChanged([CallerMemberName] string? name = null) =>
        PropertyChanged?.Invoke(this, new PropertyChangedEventArgs(name));
}
