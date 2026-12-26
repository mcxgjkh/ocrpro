using System.Collections.ObjectModel;
using System.ComponentModel;
using System.Runtime.CompilerServices;
using System.Text.Json;
using OCRPro.Core.Models;
using OCRPro.Core.Native;
using OCRPro.Core.Services;

namespace OCRPro.App.ViewModels;

public sealed class MainViewModel : INotifyPropertyChanged
{
    private readonly DocumentRepository _repository;
    private readonly List<string> _allDocumentPaths = new();
    private OcrDocumentService? _service;
    private string? _currentDocumentPath;
    private string _title = "OCR Pro";
    private string _status = "就绪";
    private string _rawJson = "";
    private string _currentPageImagePath = "";
    private string _searchQuery = "";
    private double _pageWidth = 1.0;
    private double _pageHeight = 1.0;
    private int _previewPageIndex;
    private int _pageCount;
    private int _currentPageIndex;
    private List<string> _pageImagePaths = new();
    private readonly string _settingsPath;

    public MainViewModel()
    {
        var root = Path.Combine(
            Environment.GetFolderPath(Environment.SpecialFolder.LocalApplicationData), "OCRProData");
        _repository = new DocumentRepository(root);
        _settingsPath = Path.Combine(root, "settings.json");
        LoadSettings();
        RefreshDocuments();
    }

    public ObservableCollection<DocumentEntry> Documents { get; } = new();
    /// <summary>Original page image paths of the open document (thumbnails / overview).</summary>
    public IReadOnlyList<string> PageImagePaths => _pageImagePaths;
    public int CurrentModelMode => _modelMode;
    public string DataRoot => Path.GetDirectoryName(_repository.DocumentsDir) ?? _repository.DocumentsDir;
    public string DocumentsDir => _repository.DocumentsDir;
    public ObservableCollection<NodeItem> Nodes { get; } = new();
    /// <summary>Nodes of the page currently shown in the preview/editor (synced with page nav).</summary>
    public ObservableCollection<NodeItem> CurrentPageNodes { get; } = new();

    public string Title { get => _title; private set { _title = value; OnPropertyChanged(); } }
    public string Status { get => _status; private set { _status = value; OnPropertyChanged(); } }
    public string StorageRoot => _repository.DocumentsDir;
    public string SearchQuery { get => _searchQuery; private set { _searchQuery = value; OnPropertyChanged(); } }
    public string CurrentPageImagePath
    {
        get => _currentPageImagePath;
        private set { _currentPageImagePath = value; OnPropertyChanged(); OnPropertyChanged(nameof(HasPreview)); }
    }
    public double PageWidth { get => _pageWidth; private set { _pageWidth = Math.Max(1.0, value); OnPropertyChanged(); } }
    public double PageHeight { get => _pageHeight; private set { _pageHeight = Math.Max(1.0, value); OnPropertyChanged(); } }
    public int PreviewPageIndex => _previewPageIndex;
    public bool HasPreview => !string.IsNullOrEmpty(CurrentPageImagePath) && File.Exists(CurrentPageImagePath);
    public int PageCount => _pageCount;
    public int CurrentPageIndex => _currentPageIndex;
    public string PageCounter => _pageCount > 0 ? $"{_currentPageIndex + 1} / {_pageCount}" : "0 / 0";
    public bool HasDocument => _service is not null;
    public string? CurrentDocumentPath => _currentDocumentPath;
    public bool CanGoPrev => _currentPageIndex > 0;
    public bool CanGoNext => _currentPageIndex < _pageCount - 1;

    /// <summary>Starts a fresh empty workspace; saved documents stay in the library.</summary>
    public void NewDocument()
    {
        _service?.Dispose();
        _service = null;
        _currentDocumentPath = null;
        _rawJson = "";
        Nodes.Clear();
        CurrentPageNodes.Clear();
        _pageImagePaths = new List<string>();
        _pageCount = 0;
        _currentPageIndex = 0;
        _previewPageIndex = 0;
        SelectedNode = null;
        Title = "未命名文档";
        CurrentPageImagePath = "";
        PageWidth = 1;
        PageHeight = 1;
        IsDirty = false;
        OnPropertyChanged(nameof(CurrentDocumentPath));
        OnPropertyChanged(nameof(PageCount));
        OnPropertyChanged(nameof(PageCounter));
        OnPropertyChanged(nameof(CurrentPageIndex));
        OnPropertyChanged(nameof(HasDocument));
        OnPropertyChanged(nameof(PageImagePaths));
        OnPropertyChanged(nameof(CanGoPrev));
        OnPropertyChanged(nameof(CanGoNext));
        NotifySaveState();
        Status = "新建文档：导入图片或 PDF 开始";
    }

    public void RefreshDocuments()
    {
        _allDocumentPaths.Clear();
        _allDocumentPaths.AddRange(_repository.ListDocuments());
        ApplySearchFilter();
    }

    /// <summary>Filters the document list by file name (case-insensitive); empty = show all.</summary>
    public void SetSearchQuery(string query)
    {
        SearchQuery = query ?? "";
        ApplySearchFilter();
    }

    private void ApplySearchFilter()
    {
        Documents.Clear();
        var q = _searchQuery.Trim();
        foreach (var path in _allDocumentPaths)
        {
            var fileName = Path.GetFileName(path);
            var display = fileName.EndsWith(".odm.json", StringComparison.OrdinalIgnoreCase)
                ? fileName[..^".odm.json".Length]
                : fileName;
            var match = q.Length == 0
                || fileName.Contains(q, StringComparison.OrdinalIgnoreCase)
                || display.Contains(q, StringComparison.OrdinalIgnoreCase);
            if (!match && q.Length > 0)
            {
                // Full-text search over the saved ODM JSON (notes stay local).
                try
                {
                    var info = new FileInfo(path);
                    if (info.Exists && info.Length < 4 * 1024 * 1024)
                    {
                        match = File.ReadAllText(path).Contains(q, StringComparison.OrdinalIgnoreCase);
                    }
                }
                catch
                {
                    // Unreadable document: skip content search.
                }
            }
            if (!match) continue;
            var meta = "";
            try
            {
                var info = new FileInfo(path);
                meta = $"{info.LastWriteTime:yyyy-MM-dd HH:mm} · {info.Length / 1024.0:0.#} KB";
            }
            catch
            {
                // Metadata is best-effort.
            }
            Documents.Add(new DocumentEntry { Path = path, Name = display, Meta = meta });
        }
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
        _pageCount = model.Pages.Count;
        _currentPageIndex = 0;
        _pageImagePaths = model.Pages.Select(p => p.OriginalImage ?? "").ToList();
        GoToPage(0);
        OnPropertyChanged(nameof(PageCount));
        OnPropertyChanged(nameof(HasDocument));
        OnPropertyChanged(nameof(PageImagePaths));
        OnPropertyChanged(nameof(CurrentDocumentPath));
        Status = $"已加载 {model.Pages.Count} 页，{Nodes.Count} 个文本区域";
    }

    /// <summary>Switches the current page: preview, page counter and text editor follow.</summary>
    public void GoToPage(int index)
    {
        if (_service is null || _pageCount == 0) return;
        var clamped = Math.Clamp(index, 0, _pageCount - 1);
        _currentPageIndex = clamped;
        RefreshCurrentPageNodes();
        UpdatePreviewForPage(_currentPageIndex);
        OnPropertyChanged(nameof(CurrentPageIndex));
        OnPropertyChanged(nameof(PageCounter));
        OnPropertyChanged(nameof(CanGoPrev));
        OnPropertyChanged(nameof(CanGoNext));
    }

    public void NextPage() => GoToPage(_currentPageIndex + 1);

    public void PrevPage() => GoToPage(_currentPageIndex - 1);

    private void RefreshCurrentPageNodes()
    {
        if (_service is null) return;
        try
        {
            var model = OdmJson.Parse(_service.ToJson());
            var pages = model.Pages;
            if (pages.Count == 0) { CurrentPageNodes.Clear(); return; }
            var pageIndex = pages[Math.Clamp(_currentPageIndex, 0, pages.Count - 1)].Index;
            CurrentPageNodes.Clear();
            foreach (var item in Nodes)
            {
                if (item.PageIndex == pageIndex) CurrentPageNodes.Add(item);
            }
        }
        catch
        {
            // Keep the previous page list on parse failure.
        }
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
            NotifySaveState();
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
            NotifySaveState();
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
        IsDirty = true;
        NotifySaveState();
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
            IsDirty = true;
            NotifySaveState();
            Status = "已撤销上一步";
        }
        else
        {
            Status = "没有可撤销的操作";
        }
    }

    /// <summary>True when there are unsaved edits; the window runs a 30 s autosave timer.</summary>
    public bool IsDirty { get; private set; }

    public string SaveStateLabel => IsDirty ? "未保存" : "已保存";

    private void NotifySaveState() => OnPropertyChanged(nameof(SaveStateLabel));

    public void MarkDirty() { IsDirty = true; NotifySaveState(); }

    private string SanitizeStem(string name)
    {
        var stem = string.IsNullOrWhiteSpace(name) ? "未命名文档" : name.Trim();
        if (stem.EndsWith(".odm.json", StringComparison.OrdinalIgnoreCase))
        {
            stem = stem[..^".odm.json".Length];
        }
        else if (stem.EndsWith(".pdf", StringComparison.OrdinalIgnoreCase) || stem.EndsWith(".json", StringComparison.OrdinalIgnoreCase))
        {
            stem = Path.GetFileNameWithoutExtension(stem);
        }
        var invalid = Path.GetInvalidFileNameChars();
        var sb = new System.Text.StringBuilder(stem.Length);
        foreach (var ch in stem) sb.Append(invalid.Contains(ch) ? '_' : ch);
        return sb.Length == 0 ? "未命名文档" : sb.ToString();
    }

    private string UniqueDocumentName(string title)
    {
        var stem = SanitizeStem(title);
        var candidate = stem;
        var counter = 2;
        while (File.Exists(Path.Combine(_repository.DocumentsDir, candidate + ".odm.json")))
        {
            candidate = $"{stem} ({counter++})";
        }
        return candidate;
    }

    public void Save()
    {
        if (_service is null) return;
        var json = _service.ToJson();
        _rawJson = json;
        string name;
        if (_currentDocumentPath is null)
        {
            // New import: keep every import as its own history entry instead of overwriting.
            name = UniqueDocumentName(Title);
            if (!string.Equals(Title, name, StringComparison.Ordinal)) Title = name;
        }
        else
        {
            name = Path.GetFileName(_currentDocumentPath);
        }
        _currentDocumentPath = _repository.SaveDocument(name, json);
        IsDirty = false;
        NotifySaveState();
        RefreshDocuments();
        OnPropertyChanged(nameof(CurrentDocumentPath));
        Status = "已保存: " + _currentDocumentPath;
    }

    public NodeItem? SelectedNode { get; private set; }

    public void SelectNode(NodeItem? item)
    {
        if (item is null || _service is null) return;
        if (item.PageIndex != CurrentPageNodes.FirstOrDefault()?.PageIndex)
        {
            // Selecting a node from another page (e.g. search) jumps to that page first.
            var pagePosition = FindPagePosition(item.PageIndex);
            if (pagePosition >= 0 && pagePosition != _currentPageIndex)
            {
                _currentPageIndex = pagePosition;
                RefreshCurrentPageNodes();
                UpdatePreviewForPage(_currentPageIndex);
                OnPropertyChanged(nameof(CurrentPageIndex));
                OnPropertyChanged(nameof(PageCounter));
                OnPropertyChanged(nameof(CanGoPrev));
                OnPropertyChanged(nameof(CanGoNext));
            }
        }
        UpdatePreviewForPage(item.PageIndex);
        SelectedNode = item;
        Status = $"第 {item.PageIndex + 1} 页 · 坐标 ({item.X:0}, {item.Y:0}, {item.Width:0}x{item.Height:0})";
    }

    private int FindPagePosition(int pageIndex)
    {
        if (_service is null) return -1;
        try
        {
            var model = OdmJson.Parse(_service.ToJson());
            for (var i = 0; i < model.Pages.Count; i++)
            {
                if (model.Pages[i].Index == pageIndex) return i;
            }
        }
        catch
        {
        }
        return -1;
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

    /// <summary>
    /// Stage 7: recognition model modes cycled from the toolbar. General uses the
    /// installed/bundled print model; the two handwriting modes are recognition-only
    /// and reuse the general model's detector (same rule as Android).
    /// </summary>
    private int _modelMode; // 0 = general, 1 = 中文手写, 2 = 英文手写
    public string ModelModeLabel => _modelMode switch
    {
        1 => "模型：中文手写",
        2 => "模型：英文手写",
        _ => "模型：通用",
    };

    private static readonly (string Id, string Version)[] HandwritingCandidates =
    {
        ("stage4-hwdb2all-svtrlite", "0.2.1"),
        ("stage5-iam-en-svtrlite", "0.1.0"),
    };

    /// <summary>Model search roots: user data first, then the copy bundled in the app package.</summary>
    private static string[] ModelRoots => new[]
    {
        Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.LocalApplicationData),
            "OCRProData", "Models"),
        Path.Combine(AppContext.BaseDirectory, "Assets", "BundledModels"),
    };

    public void CycleModelMode() => SetModelMode((_modelMode + 1) % 3);

    /// <summary>Selects and persists the recognition model mode (0 general, 1 zh hand, 2 en hand).</summary>
    public void SetModelMode(int mode)
    {
        mode = Math.Clamp(mode, 0, 2);
        _modelMode = mode;
        OnPropertyChanged(nameof(ModelModeLabel));
        OnPropertyChanged(nameof(CurrentModelMode));
        SaveSettings();
        var hand = HandwritingCandidates[Math.Max(0, _modelMode - 1)];
        Report(_modelMode == 0
            ? "识别模型：通用（PP-OCR 通用模型）"
            : $"识别模型：{(_modelMode == 1 ? "自研中文手写" : "自研英文手写")}（{hand.Id}@{hand.Version}，复用通用检测器）");
    }

    /// <summary>True when the selected model mode has its required files (general detector + optional rec).</summary>
    public bool IsModelAvailable(int mode)
    {
        if (FindGeneralModel() is null) return false;
        if (mode == 0) return true;
        var hand = HandwritingCandidates[Math.Clamp(mode, 1, 2) - 1];
        return FindHandwritingRec(hand.Id, hand.Version) is not null;
    }

    /// <summary>UI theme preference ("light" | "dark"), persisted with the model choice.</summary>
    private string _theme = "light";
    public string Theme => _theme;

    public void SetTheme(string theme)
    {
        _theme = string.Equals(theme, "dark", StringComparison.OrdinalIgnoreCase) ? "dark" : "light";
        OnPropertyChanged(nameof(Theme));
        SaveSettings();
    }

    /// <summary>Follow Windows light/dark setting instead of the explicit Theme value.</summary>
    private bool _followSystem;
    public bool FollowSystem => _followSystem;

    public void SetFollowSystem(bool value)
    {
        _followSystem = value;
        OnPropertyChanged(nameof(FollowSystem));
        SaveSettings();
    }

    /// <summary>Auto-save dirty edits every 30 seconds (default on).</summary>
    private bool _autoSave = true;
    public bool AutoSaveEnabled => _autoSave;

    public void SetAutoSave(bool value)
    {
        _autoSave = value;
        OnPropertyChanged(nameof(AutoSaveEnabled));
        SaveSettings();
        Report(value ? "自动保存已开启" : "自动保存已关闭");
    }

    /// <summary>Remove machine low-confidence highlights when exporting (default on).</summary>
    private bool _exportClearReview = true;
    public bool ExportClearReview => _exportClearReview;

    public void SetExportClearReview(bool value)
    {
        _exportClearReview = value;
        OnPropertyChanged(nameof(ExportClearReview));
        SaveSettings();
        Report(value ? "导出时清除低置信度提醒" : "导出时保留低置信度提醒");
    }

    private void LoadSettings()
    {
        try
        {
            if (!File.Exists(_settingsPath)) return;
            using var doc = JsonDocument.Parse(File.ReadAllText(_settingsPath));
            var root = doc.RootElement;
            if (root.TryGetProperty("modelMode", out var mode) && mode.TryGetInt32(out var m))
                _modelMode = Math.Clamp(m, 0, 2);
            if (root.TryGetProperty("theme", out var theme) && theme.ValueKind == JsonValueKind.String)
                _theme = string.Equals(theme.GetString(), "dark", StringComparison.OrdinalIgnoreCase) ? "dark" : "light";
            if (root.TryGetProperty("followSystem", out var follow) && (follow.ValueKind == JsonValueKind.True || follow.ValueKind == JsonValueKind.False))
                _followSystem = follow.GetBoolean();
            if (root.TryGetProperty("autoSave", out var autosave) && (autosave.ValueKind == JsonValueKind.True || autosave.ValueKind == JsonValueKind.False))
                _autoSave = autosave.GetBoolean();
            if (root.TryGetProperty("exportClearReview", out var clear) && (clear.ValueKind == JsonValueKind.True || clear.ValueKind == JsonValueKind.False))
                _exportClearReview = clear.GetBoolean();
        }
        catch
        {
            // Corrupt settings fall back to defaults.
        }
    }

    private void SaveSettings()
    {
        try
        {
            Directory.CreateDirectory(Path.GetDirectoryName(_settingsPath)!);
            var dict = new Dictionary<string, object>
            {
                ["modelMode"] = _modelMode,
                ["theme"] = _theme,
                ["followSystem"] = _followSystem,
                ["autoSave"] = _autoSave,
                ["exportClearReview"] = _exportClearReview,
            };
            File.WriteAllText(_settingsPath, JsonSerializer.Serialize(dict));
        }
        catch
        {
            // Settings persistence is best-effort.
        }
    }

    private static (string Det, string Rec)? FindGeneralModel()
    {
        foreach (var root in ModelRoots)
        {
            foreach (var candidate in ModelCandidates)
            {
                var dir = Path.Combine(root, "General", candidate.Id, candidate.Version);
                var det = Path.Combine(dir, candidate.Det);
                var rec = Path.Combine(dir, candidate.Rec);
                if (File.Exists(det) && File.Exists(rec)) return (det, rec);
            }
        }
        return null;
    }

    private static string? FindHandwritingRec(string id, string version)
    {
        foreach (var root in ModelRoots)
        {
            var dir = Path.Combine(root, "Custom", id, version);
            var rec = Path.Combine(dir, "rec.onnx");
            // ONNX external data must sit next to the graph file.
            if (File.Exists(rec) && File.Exists(rec + ".data")) return rec;
        }
        return null;
    }

    private (string Det, string Rec)? FindInstalledModel()
    {
        var general = FindGeneralModel();
        if (general is null) return null;
        if (_modelMode == 0) return general;
        var hand = HandwritingCandidates[_modelMode - 1];
        var rec = FindHandwritingRec(hand.Id, hand.Version);
        return rec is null ? null : (general.Value.Det, rec);
    }

    private string ModelMissingMessage() => _modelMode == 0
        ? "尚未安装 OCR 模型（PP-OCRv6 tiny/small 等），可用 tools/fetch_models.py 下载并校验，或使用已内置模型的 CI 安装包。"
        : "未找到自研手写模型（应随 CI 安装包内置于 Assets/BundledModels/Custom/，或手动放到 %LOCALAPPDATA%\\OCRProData\\Models\\Custom\\）；可点工具栏「模型」切回通用模型。";

    /// <summary>Imports a digital PDF through its native text layer (fast path, no OCR).</summary>
    public void ImportPdfText(string nativeText, string sourceName)
    {
        try
        {
            var title = Path.GetFileNameWithoutExtension(sourceName ?? "");
            if (string.IsNullOrWhiteSpace(title)) title = "PDF 文档";
            var json = TextLayerDocumentBuilder.Build(title, nativeText, sourceName ?? "");
            LoadJson(json, null);
            Save();
            Report($"PDF 文字层导入完成：{PageCount} 页（未做版面重建）");
        }
        catch (Exception ex)
        {
            Report("PDF 文字层导入失败: " + ex.Message);
        }
    }

    public void RecognizeImage(string imagePath) => RecognizeImages(new[] { imagePath }, "OCR Pro");

    public sealed record RecognitionOutcome(string? Json, string? Error);

    /// <summary>
    /// Thread-safe engine-only recognition: does not touch bound collections, so callers may
    /// run it on a worker thread and then call <see cref="ApplyRecognition"/> on the UI thread.
    /// </summary>
    public RecognitionOutcome RecognizeToJson(IReadOnlyList<string> imagePaths, string title = "OCR Pro PDF")
    {
        if (imagePaths.Count == 0) return new RecognitionOutcome(null, "没有可识别的页面图片。");
        var model = FindInstalledModel();
        if (model is null) return new RecognitionOutcome(null, ModelMissingMessage());
        try
        {
            using var engine = OcrEngineService.CreateOnnx(model.Value.Det, model.Value.Rec, 2);
            using var document = engine.ProcessImages(imagePaths, title);
            return new RecognitionOutcome(document.ToJson(), null);
        }
        catch (Exception ex)
        {
            return new RecognitionOutcome(null, "识别失败: " + ex.Message);
        }
    }

    /// <summary>Applies a recognition result on the UI thread and saves the ODM document.</summary>
    public void ApplyRecognition(RecognitionOutcome outcome, int pageCount)
    {
        if (outcome.Json is null)
        {
            Report(outcome.Error ?? "识别失败");
            return;
        }
        LoadJson(outcome.Json, null);
        Save();
        Report($"识别完成：{pageCount} 页，{Nodes.Count} 个文本区域");
    }

    /// <summary>Recognizes one or more page images into a new multi-page ODM and saves it.</summary>
    public void RecognizeImages(IReadOnlyList<string> imagePaths, string title = "OCR Pro PDF")
        => ApplyRecognition(RecognizeToJson(imagePaths, title), imagePaths.Count);

    public void ExportDocx(string path, bool preserveLayout, bool includeReview)
    {
        if (_service is null) return;
        try
        {
            _service.ExportDocx(path, preserveLayout, includeReview);
            Status = "已导出 DOCX: " + path;
            Report("已导出 DOCX: " + path);
        }
        catch (Exception ex)
        {
            Status = ex.Message;
        }
    }

    /// <summary>Exports the searchable fidelity PDF using every page's original image.</summary>
    public void ExportPdfFidelity(string path)
    {
        if (_service is null) return;
        try
        {
            var model = OdmJson.Parse(_service.ToJson());
            var images = model.Pages
                .Select(p => p.OriginalImage)
                .Where(p => !string.IsNullOrEmpty(p) && File.Exists(p))
                .ToArray();
            _service.ExportPdf(path, images);
            Report("已导出保真 PDF: " + path);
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
            Report("已导出 PDF: " + path);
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
