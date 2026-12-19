using Microsoft.UI.Xaml;
using Microsoft.UI.Xaml.Controls;
using Microsoft.UI.Xaml.Media;
using Microsoft.UI.Xaml.Media.Imaging;
using Microsoft.UI.Xaml.Shapes;
using OCRPro.App.Services;
using OCRPro.App.ViewModels;
using OCRPro.Core.Services;
using Windows.Storage.Pickers;
using WinRT.Interop;

namespace OCRPro.App;

public sealed partial class MainWindow : Window
{
    private readonly DispatcherTimer _autosaveTimer;
    public MainViewModel ViewModel { get; } = new();

    public MainWindow()
    {
        // Autosave every 30 s while there are unsaved edits (plan 10.2).
        _autosaveTimer = new DispatcherTimer { Interval = TimeSpan.FromSeconds(30) };
        _autosaveTimer.Tick += OnAutosaveTick;
        _autosaveTimer.Start();
        InitializeComponent();
        Title = "OCR Pro";
        ViewModel.PropertyChanged += (_, e) =>
        {
            if (e.PropertyName is nameof(MainViewModel.CurrentPageImagePath)
                or nameof(MainViewModel.PageWidth) or nameof(MainViewModel.PageHeight))
            {
                UpdatePreview();
            }
        };
    }

    private void UpdatePreview()
    {
        PageSurface.Width = ViewModel.PageWidth;
        PageSurface.Height = ViewModel.PageHeight;
        OverlayCanvas.Children.Clear();
        if (!ViewModel.HasPreview)
        {
            PageImage.Source = null;
            PreviewBorder.Visibility = Visibility.Collapsed;
            return;
        }
        PreviewBorder.Visibility = Visibility.Visible;
        try
        {
            PageImage.Source = new BitmapImage(new Uri(ViewModel.CurrentPageImagePath));
        }
        catch
        {
            PageImage.Source = null;
            return;
        }
        foreach (var node in ViewModel.Nodes)
        {
            if (node.PageIndex != ViewModel.PreviewPageIndex) continue;
            var selected = ReferenceEquals(node, ViewModel.SelectedNode);
            if (!selected && !node.IsHighlighted) continue;
            var rect = new Rectangle
            {
                Width = Math.Max(1, node.Width),
                Height = Math.Max(1, node.Height),
                StrokeThickness = selected ? 4 : 2,
                Stroke = new SolidColorBrush(selected
                    ? Microsoft.UI.ColorHelper.FromArgb(204, 21, 101, 192)
                    : Microsoft.UI.ColorHelper.FromArgb(255, 230, 81, 0)),
                Fill = selected
                    ? new SolidColorBrush(Microsoft.UI.ColorHelper.FromArgb(40, 21, 101, 192))
                    : null,
            };
            Canvas.SetLeft(rect, node.X);
            Canvas.SetTop(rect, node.Y);
            OverlayCanvas.Children.Add(rect);
        }
    }

    private void OnNewWindow(object sender, RoutedEventArgs e)
    {
        new MainWindow().Activate();
    }

    private async void OnOpenDocument(object sender, RoutedEventArgs e)
    {
        var picker = new FileOpenPicker();
        picker.FileTypeFilter.Add(".json");
        InitializeWithWindow.Initialize(picker, WindowNative.GetWindowHandle(this));
        var file = await picker.PickSingleFileAsync();
        if (file is null) return;
        try
        {
            ViewModel.OpenDocument(file.Path);
            UpdatePreview();
        }
        catch (Exception ex)
        {
            ViewModel.Report("打开失败: " + ex.Message);
        }
    }

    private async void OnImportImage(object sender, RoutedEventArgs e)
    {
        var picker = new FileOpenPicker();
        foreach (var ext in new[] { ".jpg", ".jpeg", ".png", ".webp", ".pdf" })
            picker.FileTypeFilter.Add(ext);
        InitializeWithWindow.Initialize(picker, WindowNative.GetWindowHandle(this));
        var file = await picker.PickSingleFileAsync();
        if (file is null) return;
        if (file.FileType.Equals(".pdf", StringComparison.OrdinalIgnoreCase))
        {
            try
            {
                ViewModel.Report($"正在读取 PDF {file.Name} …");
                var nativeText = await Task.Run(() => PdfTextLayerService.TryExtract(file.Path));
                if (!string.IsNullOrWhiteSpace(nativeText))
                {
                    ViewModel.ImportPdfText(nativeText, file.Name);
                }
                else
                {
                    ViewModel.Report($"PDF 无文字层，正在渲染 {file.Name} …");
                    var pages = await PdfPageRenderer.RenderAsync(file);
                    ViewModel.Report($"正在本地识别 {pages.Count} 页 …");
                    var pagePaths = pages.ToArray();
                    await Task.Run(() => ViewModel.RecognizeImages(pagePaths, "OCR Pro PDF"));
                }
            }
            catch (Exception ex)
            {
                ViewModel.Report("PDF 导入失败: " + ex.Message);
            }
        }
        else
        {
            ViewModel.Report($"正在识别 {file.Name} …");
            var path = file.Path;
            await Task.Run(() => ViewModel.RecognizeImage(path));
        }
        UpdatePreview();
    }

    private async void OnImportBatch(object sender, RoutedEventArgs e)
    {
        var picker = new FileOpenPicker();
        foreach (var ext in new[] { ".jpg", ".jpeg", ".png", ".webp" })
            picker.FileTypeFilter.Add(ext);
        InitializeWithWindow.Initialize(picker, WindowNative.GetWindowHandle(this));
        var files = await picker.PickMultipleFilesAsync();
        if (files is null || files.Count == 0) return;
        var paths = files.Select(f => f.Path).ToArray();
        ViewModel.Report($"正在本地批量识别 {paths.Length} 张图片 …");
        await Task.Run(() => ViewModel.RecognizeImages(paths, "OCR Pro 批量"));
        UpdatePreview();
    }

    private void OnDocumentSelected(object sender, SelectionChangedEventArgs e)
    {
        if (sender is ListBox { SelectedItem: string path })
        {
            try
            {
                ViewModel.OpenDocument(path);
                UpdatePreview();
            }
            catch (Exception ex)
            {
                ViewModel.Report("加载失败: " + ex.Message);
            }
        }
    }

    private void OnNodeSelected(object sender, SelectionChangedEventArgs e)
    {
        if (sender is ListView { SelectedItem: NodeItem item })
        {
            ViewModel.SelectNode(item);
            UpdatePreview();
        }
    }

    private void OnNodeTextBoxLostFocus(object sender, RoutedEventArgs e)
    {
        if (sender is TextBox { DataContext: NodeItem item } box)
        {
            ViewModel.ApplyEdit(item, box.Text);
        }
    }

    private void OnConfirmNode(object sender, RoutedEventArgs e)
    {
        if (sender is FrameworkElement { DataContext: NodeItem item })
        {
            ViewModel.Confirm(item);
            UpdatePreview();
        }
    }

    private void OnSave(object sender, RoutedEventArgs e) => ViewModel.Save();

    private void OnRedo(object sender, RoutedEventArgs e) => ViewModel.Redo();

    private void OnConfirmAll(object sender, RoutedEventArgs e) => ViewModel.ConfirmAllReview();

    private void OnAutosaveTick(object? sender, object e)
    {
        if (ViewModel.IsDirty) ViewModel.Save();
    }

    private void OnUndo(object sender, RoutedEventArgs e)
    {
        ViewModel.Undo();
        UpdatePreview();
    }

    private void OnClearCache(object sender, RoutedEventArgs e) => ViewModel.ClearCache();

    private async void OnExportDocx(object sender, RoutedEventArgs e)
    {
        var picker = new FileSavePicker();
        picker.FileTypeChoices.Add("Word 文档", new List<string> { ".docx" });
        picker.SuggestedFileName = ViewModel.Title;
        InitializeWithWindow.Initialize(picker, WindowNative.GetWindowHandle(this));
        var file = await picker.PickSaveFileAsync();
        if (file is not null) ViewModel.ExportDocx(file.Path, preserveLayout: false, includeReview: false);
    }

    private async void OnExportPdf(object sender, RoutedEventArgs e)
    {
        var picker = new FileSavePicker();
        picker.FileTypeChoices.Add("PDF 文档", new List<string> { ".pdf" });
        picker.SuggestedFileName = ViewModel.Title;
        InitializeWithWindow.Initialize(picker, WindowNative.GetWindowHandle(this));
        var file = await picker.PickSaveFileAsync();
        if (file is not null) ViewModel.ExportPdf(file.Path);
    }
}
