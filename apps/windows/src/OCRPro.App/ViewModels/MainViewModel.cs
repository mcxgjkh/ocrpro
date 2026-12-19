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
        Status = $"已加载 {model.Pages.Count} 页，{Nodes.Count} 个文本区域";
    }

    public void ApplyEdit(NodeItem item, string newText)
    {
        if (_service is null || item.Text == newText) return;
        if (_service.ApplyEdit(item.PageIndex, item.Id, newText))
        {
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
            item.Confirmed = true;
            item.NeedsReview = false;
            Status = "已确认";
        }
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

    public void Save()
    {
        if (_service is null) return;
        var json = _service.ToJson();
        _rawJson = json;
        var name = _currentDocumentPath is null ? Title : Path.GetFileName(_currentDocumentPath);
        _currentDocumentPath = _repository.SaveDocument(name, json);
        RefreshDocuments();
        Status = "已保存: " + _currentDocumentPath;
    }

    public void RecognizeImage(string imagePath)
    {
        var modelDir = Path.Combine(
            Environment.GetFolderPath(Environment.SpecialFolder.LocalApplicationData),
            "OCRProData", "Models", "General", "rapidocr-ppocrv4-onnx", "1.4.4");
        var det = Path.Combine(modelDir, "ch_PP-OCRv4_det_infer.onnx");
        var rec = Path.Combine(modelDir, "ch_PP-OCRv4_rec_infer.onnx");
        if (!File.Exists(det) || !File.Exists(rec))
        {
            Report("尚未安装 OCR 模型（det/rec），请先用 tools/fetch_models.py 或模型管理安装。");
            return;
        }
        try
        {
            using var engine = OcrEngineService.CreateOnnx(det, rec, 2);
            using var document = engine.ProcessImages(new[] { imagePath }, "OCR Pro");
            LoadJson(document.ToJson(), null);
            Save();
            Report($"识别完成：{Nodes.Count} 个文本区域");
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
