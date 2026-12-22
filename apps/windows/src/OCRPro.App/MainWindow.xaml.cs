using Microsoft.UI.Xaml;
using Microsoft.UI.Xaml.Controls;
using Microsoft.UI.Xaml.Input;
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

    // Column drag state (stage-6 three-column layout).
    private Border? _dragSplitter;
    private double _dragStartX;
    private double _dragStartWidth;
    private double _leftPreferredWidth = 260;
    private double _rightPreferredWidth = 380;

    public MainWindow()
    {
        // Autosave every 30 s while there are unsaved edits.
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
            if (e.PropertyName is nameof(MainViewModel.PageCounter)
                or nameof(MainViewModel.CurrentPageIndex))
            {
                UpdatePageNav();
            }
        };
        ViewModel.Documents.CollectionChanged += (_, _) => UpdateEmptyHint();
        RootGrid.SizeChanged += (_, e) => ApplyResponsiveLayout(e.NewSize.Width);
        RootGrid.Loaded += (_, _) =>
        {
            ApplyResponsiveLayout(RootGrid.ActualWidth);
            UpdateEmptyHint();
            UpdatePageNav();
        };
        // Ctrl+wheel (and touch pinch) zoom inside the page preview.
        PreviewScroller.AddHandler(UIElement.PointerWheelChangedEvent,
            new PointerEventHandler(OnPreviewPointerWheel), true);
        UpdatePageNav();
    }

    private void UpdateEmptyHint()
    {
        EmptyDocumentsHint.Visibility = ViewModel.Documents.Count == 0 ? Visibility.Visible : Visibility.Collapsed;
    }

    private void UpdatePageNav()
    {
        PrevPageButton.IsEnabled = ViewModel.CanGoPrev;
        NextPageButton.IsEnabled = ViewModel.CanGoNext;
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
                    ? Microsoft.UI.ColorHelper.FromArgb(204, 189, 125, 93)
                    : Microsoft.UI.ColorHelper.FromArgb(255, 228, 200, 120)),
                Fill = selected
                    ? new SolidColorBrush(Microsoft.UI.ColorHelper.FromArgb(40, 189, 125, 93))
                    : null,
            };
            Canvas.SetLeft(rect, node.X);
            Canvas.SetTop(rect, node.Y);
            OverlayCanvas.Children.Add(rect);
        }
    }

    // ---------------- Responsive three-column layout (plan §13.3) ----------------

    private void ApplyResponsiveLayout(double width)
    {
        if (width >= 1024)
        {
            // Wide window: full three-column editor.
            SetColumn(LeftPanel, LeftColumn, LeftSplitter, _leftPreferredWidth, true);
            SetColumn(RightPanel, RightColumn, RightSplitter, _rightPreferredWidth, true);
        }
        else if (width >= 680)
        {
            // Medium window: preview + text editor (left nav collapses).
            SetColumn(LeftPanel, LeftColumn, LeftSplitter, 0, false);
            SetColumn(RightPanel, RightColumn, RightSplitter, _rightPreferredWidth, true);
        }
        else
        {
            // Narrow window: single main view.
            SetColumn(LeftPanel, LeftColumn, LeftSplitter, 0, false);
            SetColumn(RightPanel, RightColumn, RightSplitter, 0, false);
        }
    }

    private static void SetColumn(FrameworkElement panel, ColumnDefinition column,
        FrameworkElement splitter, double width, bool visible)
    {
        panel.Visibility = visible ? Visibility.Visible : Visibility.Collapsed;
        splitter.Visibility = visible ? Visibility.Visible : Visibility.Collapsed;
        column.Width = new GridLength(visible ? width : 0);
    }

    private void OnSplitterPressed(object sender, PointerRoutedEventArgs e)
    {
        _dragSplitter = sender as Border;
        _dragSplitter?.CapturePointer(e.Pointer);
        _dragStartX = e.GetCurrentPoint(RootGrid).Position.X;
        _dragStartWidth = ReferenceEquals(_dragSplitter, LeftSplitter) ? _leftPreferredWidth : _rightPreferredWidth;
    }

    private void OnSplitterMoved(object sender, PointerRoutedEventArgs e)
    {
        if (_dragSplitter is null) return;
        var x = e.GetCurrentPoint(RootGrid).Position.X;
        if (ReferenceEquals(_dragSplitter, LeftSplitter))
        {
            _leftPreferredWidth = Math.Clamp(_dragStartWidth + (x - _dragStartX), 200, 420);
            LeftColumn.Width = new GridLength(_leftPreferredWidth);
        }
        else if (ReferenceEquals(_dragSplitter, RightSplitter))
        {
            _rightPreferredWidth = Math.Clamp(_dragStartWidth - (x - _dragStartX), 280, 680);
            RightColumn.Width = new GridLength(_rightPreferredWidth);
        }
    }

    private void OnSplitterReleased(object sender, PointerRoutedEventArgs e)
    {
        _dragSplitter?.ReleasePointerCapture(e.Pointer);
        _dragSplitter = null;
    }

    // ---------------- Zoom / navigation / shortcuts ----------------

    private void OnPreviewPointerWheel(object sender, PointerRoutedEventArgs e)
    {
        var point = e.GetCurrentPoint(PreviewScroller);
        float zoom = PreviewScroller.ZoomFactor;
        zoom *= point.Properties.MouseWheelDelta > 0 ? 1.12f : 1f / 1.12f;
        zoom = Math.Clamp(zoom, 0.5f, 4f);
        PreviewScroller.ChangeView(null, null, zoom, true);
        e.Handled = true;
    }

    private void OnPrevPage(object sender, RoutedEventArgs e)
    {
        ViewModel.PrevPage();
        UpdatePreview();
        UpdatePageNav();
    }

    private void OnNextPage(object sender, RoutedEventArgs e)
    {
        ViewModel.NextPage();
        UpdatePreview();
        UpdatePageNav();
    }

    private void OnSearchAccelerator(KeyboardAccelerator sender, KeyboardAcceleratorInvokedEventArgs args)
    {
        SearchBox.Focus(FocusState.Programmatic);
        SearchBox.SelectAll();
        args.Handled = true;
    }

    private void OnEscapeAccelerator(KeyboardAccelerator sender, KeyboardAcceleratorInvokedEventArgs args)
    {
        if (SearchBox.Text.Length > 0)
        {
            SearchBox.Text = "";
        }
        RootGrid.Focus(FocusState.Programmatic);
        args.Handled = true;
    }

    private void OnPageDownAccelerator(KeyboardAccelerator sender, KeyboardAcceleratorInvokedEventArgs args)
    {
        ViewModel.NextPage();
        UpdatePreview();
        UpdatePageNav();
        args.Handled = true;
    }

    private void OnPageUpAccelerator(KeyboardAccelerator sender, KeyboardAcceleratorInvokedEventArgs args)
    {
        ViewModel.PrevPage();
        UpdatePreview();
        UpdatePageNav();
        args.Handled = true;
    }

    private void OnSearchTextChanged(object sender, TextChangedEventArgs e)
    {
        ViewModel.SetSearchQuery(SearchBox.Text);
        UpdateEmptyHint();
    }

    private void OnModelToggle(object sender, RoutedEventArgs e)
    {
        ViewModel.CycleModelMode();
    }

    private void OnThemeToggle(object sender, RoutedEventArgs e)
    {
        var next = RootGrid.RequestedTheme == ElementTheme.Dark ? ElementTheme.Light : ElementTheme.Dark;
        RootGrid.RequestedTheme = next;
        ThemeButtonLabel.Text = next == ElementTheme.Dark ? "浅色" : "深色";
        UpdatePreview();
    }

    // ---------------- Document / import / edit handlers ----------------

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
            UpdatePageNav();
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
        UpdatePageNav();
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
        UpdatePageNav();
    }

    private void OnDocumentSelected(object sender, SelectionChangedEventArgs e)
    {
        if (sender is ListBox { SelectedItem: string path })
        {
            try
            {
                ViewModel.OpenDocument(path);
                UpdatePreview();
                UpdatePageNav();
            }
            catch (Exception ex)
            {
                ViewModel.Report("加载失败: " + ex.Message);
            }
        }
        else if (sender is ListView { SelectedItem: string path2 })
        {
            try
            {
                ViewModel.OpenDocument(path2);
                UpdatePreview();
                UpdatePageNav();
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
            UpdatePageNav();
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

    private async void OnExportPdfFidelity(object sender, RoutedEventArgs e)
    {
        var picker = new FileSavePicker();
        picker.FileTypeChoices.Add("PDF 文档（原稿保真）", new List<string> { ".pdf" });
        picker.SuggestedFileName = ViewModel.Title + "_原稿";
        InitializeWithWindow.Initialize(picker, WindowNative.GetWindowHandle(this));
        var file = await picker.PickSaveFileAsync();
        if (file is not null) ViewModel.ExportPdfFidelity(file.Path);
    }
}
