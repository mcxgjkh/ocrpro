using System.Diagnostics;
using System.Text;
using Path = System.IO.Path;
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

    // Thumbnail strip cache (rebuilt only when the document/page list changes).
    private string _thumbKey = "";
    private readonly List<Border> _thumbBorders = new();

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
                RefreshThumbnails();
            }
            if (e.PropertyName is nameof(MainViewModel.PageCount)
                or nameof(MainViewModel.PageImagePaths))
            {
                RefreshThumbnails();
            }
            if (e.PropertyName is nameof(MainViewModel.HasDocument))
            {
                UpdateWelcome();
            }
        };
        ViewModel.Documents.CollectionChanged += (_, _) => UpdateEmptyHint();
        RootGrid.SizeChanged += (_, e) => ApplyResponsiveLayout(e.NewSize.Width);
        RootGrid.Loaded += (_, _) =>
        {
            ApplyResponsiveLayout(RootGrid.ActualWidth);
            UpdateEmptyHint();
            UpdatePageNav();
            ApplyTheme();
            UpdateWelcome();
            RefreshThumbnails();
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

    private void UpdateWelcome()
    {
        WelcomePanel.Visibility = ViewModel.HasDocument ? Visibility.Collapsed : Visibility.Visible;
    }

    private void ApplyTheme()
    {
        var dark = ViewModel.Theme == "dark";
        RootGrid.RequestedTheme = dark ? ElementTheme.Dark : ElementTheme.Light;
        ThemeButtonLabel.Text = dark ? "浅色" : "深色";
        UpdatePreview();
    }

    private void SetTheme(string theme)
    {
        ViewModel.SetTheme(theme);
        ApplyTheme();
    }

    /// <summary>Runs recognition off the UI thread, then applies the ODM on the UI thread.</summary>
    private async Task RunRecognitionAsync(string[] paths, string title)
    {
        ViewModel.Report($"正在本地识别 {paths.Length} 页…");
        var outcome = await Task.Run(() => ViewModel.RecognizeToJson(paths, title));
        ViewModel.ApplyRecognition(outcome, paths.Length);
        UpdatePreview();
        UpdatePageNav();
        RefreshThumbnails();
        UpdateWelcome();
    }

    private Windows.UI.Color Surface1Color() => ViewModel.Theme == "dark"
        ? Windows.UI.Color.FromArgb(255, 0x20, 0x29, 0x23)
        : Windows.UI.Color.FromArgb(255, 0xFF, 0xFF, 0xFF);

    private Windows.UI.Color Surface2Color() => ViewModel.Theme == "dark"
        ? Windows.UI.Color.FromArgb(255, 0x28, 0x33, 0x2C)
        : Windows.UI.Color.FromArgb(255, 0xEC, 0xEE, 0xE8);

    private Windows.UI.Color BorderColor() => ViewModel.Theme == "dark"
        ? Windows.UI.Color.FromArgb(255, 0x39, 0x46, 0x3E)
        : Windows.UI.Color.FromArgb(255, 0xDD, 0xE2, 0xDB);

    private Windows.UI.Color AccentColor() => ViewModel.Theme == "dark"
        ? Windows.UI.Color.FromArgb(255, 0x92, 0xC7, 0xA9)
        : Windows.UI.Color.FromArgb(255, 0x2F, 0x6B, 0x57);

    private Windows.UI.Color WarmColor() => ViewModel.Theme == "dark"
        ? Windows.UI.Color.FromArgb(255, 0xD6, 0x9A, 0x7C)
        : Windows.UI.Color.FromArgb(255, 0xB9, 0x6E, 0x4D);

    private void RefreshThumbnails()
    {
        var paths = ViewModel.PageImagePaths;
        var key = ViewModel.Title + "|" + paths.Count + "|" + string.Join(";", paths);
        if (key != _thumbKey)
        {
            _thumbKey = key;
            _thumbBorders.Clear();
            ThumbnailStrip.Children.Clear();
            for (var i = 0; i < paths.Count; i++)
            {
                var index = i;
                var image = new Image { Width = 84, Height = 58, Stretch = Stretch.UniformToFill };
                try
                {
                    if (!string.IsNullOrEmpty(paths[i]) && File.Exists(paths[i]))
                    {
                        image.Source = new BitmapImage(new Uri(paths[i])) { DecodePixelWidth = 168 };
                    }
                }
                catch
                {
                    // Unreadable image: keep an empty thumbnail tile.
                }
                var border = new Border
                {
                    Width = 94,
                    Height = 68,
                    CornerRadius = new CornerRadius(8),
                    BorderThickness = new Thickness(1),
                    Background = new SolidColorBrush(Surface2Color()),
                    Child = image,
                    Tag = index,
                };
                ToolTipService.SetToolTip(border, $"第 {index + 1} 页");
                border.Tapped += (_, _) => ViewModel.GoToPage(index);
                _thumbBorders.Add(border);
                ThumbnailStrip.Children.Add(border);
            }
        }
        var accent = AccentColor();
        for (var i = 0; i < _thumbBorders.Count; i++)
        {
            var current = i == ViewModel.CurrentPageIndex;
            _thumbBorders[i].BorderThickness = new Thickness(current ? 3 : 1);
            _thumbBorders[i].BorderBrush = current
                ? new SolidColorBrush(accent)
                : new SolidColorBrush(BorderColor());
        }
        ThumbnailScroller.Visibility = _thumbBorders.Count > 1 ? Visibility.Visible : Visibility.Collapsed;
    }

    private async void OnPageOverview(object sender, RoutedEventArgs e)
    {
        if (!ViewModel.HasDocument || ViewModel.PageCount == 0)
        {
            ViewModel.Report("请先打开或识别一篇文档，再查看页面总览。");
            return;
        }
        var grid = new Grid { ColumnSpacing = 10, RowSpacing = 10, Padding = new Thickness(4) };
        for (var c = 0; c < 4; c++) grid.ColumnDefinitions.Add(new ColumnDefinition { Width = GridLength.Auto });
        var rows = (ViewModel.PageCount + 3) / 4;
        for (var rowIndex = 0; rowIndex < rows; rowIndex++) grid.RowDefinitions.Add(new RowDefinition { Height = GridLength.Auto });
        ContentDialog? dialog = null;
        for (var i = 0; i < ViewModel.PageCount; i++)
        {
            var index = i;
            var stack = new StackPanel { Spacing = 4 };
            var image = new Image { Width = 150, Height = 104, Stretch = Stretch.UniformToFill };
            try
            {
                var path = ViewModel.PageImagePaths.ElementAtOrDefault(i);
                if (!string.IsNullOrEmpty(path) && File.Exists(path))
                    image.Source = new BitmapImage(new Uri(path)) { DecodePixelWidth = 300 };
            }
            catch
            {
            }
            stack.Children.Add(image);
            stack.Children.Add(new TextBlock { Text = $"第 {i + 1} 页", FontSize = 11, HorizontalAlignment = HorizontalAlignment.Center });
            var button = new Button
            {
                Content = stack,
                Padding = new Thickness(6),
                CornerRadius = new CornerRadius(8),
                BorderThickness = new Thickness(i == ViewModel.CurrentPageIndex ? 2 : 1),
                Background = new SolidColorBrush(Surface1Color()),
            };
            button.Click += (_, _) =>
            {
                ViewModel.GoToPage(index);
                RefreshThumbnails();
                dialog?.Hide();
            };
            Grid.SetRow(button, i / 4);
            Grid.SetColumn(button, i % 4);
            grid.Children.Add(button);
        }
        dialog = new ContentDialog
        {
            XamlRoot = RootGrid.XamlRoot,
            Title = $"页面总览（共 {ViewModel.PageCount} 页）",
            Content = new ScrollViewer { Content = grid, MaxHeight = 460, MaxWidth = 720 },
            CloseButtonText = "关闭",
        };
        await dialog.ShowAsync();
    }

    private void OpenFolder(string path)
    {
        try
        {
            Directory.CreateDirectory(path);
            Process.Start(new ProcessStartInfo("explorer.exe", $"\"{path}\"") { UseShellExecute = true });
        }
        catch (Exception ex)
        {
            ViewModel.Report("无法打开目录: " + ex.Message);
        }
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
                Stroke = new SolidColorBrush(selected ? AccentColor() : WarmColor()),
                Fill = selected
                    ? new SolidColorBrush(AccentColor()) { Opacity = 0.16 }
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

    private async void OnModelToggle(object sender, RoutedEventArgs e)
    {
        var panel = new StackPanel { Spacing = 8, MinWidth = 460 };
        var options = new (int Mode, string Title, string Desc)[]
        {
            (0, "通用 · PP-OCRv6 tiny（内置，检测 + 识别）", "印刷体与一般手写；提供文字检测，自研手写模型也复用它。"),
            (1, "自研中文手写 SVTR-Lite 0.2.1（内置，仅识别）", "CASIA-HWDB2.x 官方 test CER 0.2928（实验）；复用通用检测器。"),
            (2, "自研英文手写 SVTR-Lite 0.1.0（内置，仅识别）", "IAM 锁定 test CER 0.374（实验）；复用通用检测器。"),
        };
        var radios = new List<RadioButton>();
        foreach (var option in options)
        {
            var available = ViewModel.IsModelAvailable(option.Mode);
            var radio = new RadioButton
            {
                Content = option.Title,
                GroupName = "ocrproModelMode",
                IsChecked = ViewModel.CurrentModelMode == option.Mode,
                IsEnabled = available,
                Tag = option.Mode,
            };
            radios.Add(radio);
            panel.Children.Add(radio);
            panel.Children.Add(new TextBlock
            {
                Text = $"{option.Desc}  [{(available ? "可用" : "未找到模型文件")}]",
                FontSize = 12,
                TextWrapping = TextWrapping.Wrap,
                Opacity = 0.75,
                Margin = new Thickness(28, -4, 0, 2),
            });
        }
        panel.Children.Add(new TextBlock
        {
            Text = "自研手写模型为仅识别模型，复用通用模型的检测器；权重仅限个人研究使用，不得再分发或商用。",
            FontSize = 11,
            TextWrapping = TextWrapping.Wrap,
            Opacity = 0.65,
            Margin = new Thickness(0, 4, 0, 0),
        });
        var openDir = new Button { Content = "打开模型目录" };
        openDir.Click += (_, _) => OpenFolder(Path.Combine(
            Environment.GetFolderPath(Environment.SpecialFolder.LocalApplicationData), "OCRProData", "Models"));
        panel.Children.Add(openDir);
        var dialog = new ContentDialog
        {
            XamlRoot = RootGrid.XamlRoot,
            Title = "模型中心",
            Content = new ScrollViewer { Content = panel, MaxHeight = 420 },
            PrimaryButtonText = "使用所选模型",
            CloseButtonText = "关闭",
            DefaultButton = ContentDialogButton.Primary,
        };
        dialog.PrimaryButtonClick += (_, _) =>
        {
            var chosen = radios.FirstOrDefault(r => r.IsChecked == true);
            if (chosen?.Tag is int mode) ViewModel.SetModelMode(mode);
        };
        await dialog.ShowAsync();
    }

    private void OnThemeToggle(object sender, RoutedEventArgs e)
    {
        SetTheme(ViewModel.Theme == "dark" ? "light" : "dark");
    }

    private async void OnSettingsClick(object sender, RoutedEventArgs e)
    {
        var panel = new StackPanel { Spacing = 8, MinWidth = 480 };
        void Header(string text) => panel.Children.Add(new TextBlock
        {
            Text = text,
            FontWeight = Microsoft.UI.Text.FontWeights.SemiBold,
            Margin = new Thickness(0, 8, 0, 0),
        });

        Header("外观");
        var themeRow = new StackPanel { Orientation = Orientation.Horizontal, Spacing = 8 };
        var btnLight = new Button { Content = "浅色" };
        var btnDark = new Button { Content = "深色" };
        btnLight.Click += (_, _) => { SetTheme("light"); ViewModel.Report("主题：浅色（已保存）"); };
        btnDark.Click += (_, _) => { SetTheme("dark"); ViewModel.Report("主题：深色（已保存）"); };
        themeRow.Children.Add(btnLight);
        themeRow.Children.Add(btnDark);
        panel.Children.Add(themeRow);

        Header("识别模型");
        panel.Children.Add(new TextBlock
        {
            Text = $"当前：{ViewModel.ModelModeLabel}（在工具栏「模型」中切换）",
            FontSize = 12,
            TextWrapping = TextWrapping.Wrap,
        });

        Header("数据与隐私");
        panel.Children.Add(new TextBlock
        {
            Text = "识别、编辑、导出全部在本机完成，笔记与原文不会自动上传；已保存文档位于本机数据目录。",
            FontSize = 12,
            TextWrapping = TextWrapping.Wrap,
            Opacity = 0.8,
        });
        var dataRow = new StackPanel { Orientation = Orientation.Horizontal, Spacing = 8 };
        var openData = new Button { Content = "打开数据目录" };
        openData.Click += (_, _) => OpenFolder(ViewModel.DataRoot);
        var clearCache = new Button { Content = "清理缓存" };
        clearCache.Click += (_, _) => { ViewModel.ClearCache(); ViewModel.Report(ViewModel.Status); };
        dataRow.Children.Add(openData);
        dataRow.Children.Add(clearCache);
        panel.Children.Add(dataRow);

        Header("诊断");
        var crashPath = Path.Combine(
            Environment.GetFolderPath(Environment.SpecialFolder.LocalApplicationData), "OCRPro", "logs", "crash.log");
        string crashText = "暂无崩溃记录。";
        try
        {
            if (File.Exists(crashPath))
            {
                crashText = File.ReadAllText(crashPath);
                if (crashText.Length > 2000) crashText = crashText[^2000..];
            }
        }
        catch
        {
        }
        panel.Children.Add(new TextBlock
        {
            Text = "本地崩溃日志（不会自动上传）：" + crashPath,
            FontSize = 12,
            TextWrapping = TextWrapping.Wrap,
            Opacity = 0.8,
        });
        panel.Children.Add(new TextBox
        {
            Text = crashText,
            IsReadOnly = true,
            AcceptsReturn = true,
            TextWrapping = TextWrapping.Wrap,
            MaxHeight = 90,
            FontSize = 11,
        });
        var openLog = new Button { Content = "打开日志目录" };
        openLog.Click += (_, _) => OpenFolder(Path.GetDirectoryName(crashPath)!);
        panel.Children.Add(openLog);

        Header("关于");
        panel.Children.Add(new TextBlock
        {
            Text = "OCR Pro 0.8.0 · 代码 AGPL-3.0-only · 模型许可见仓库 LICENSES.md 与 docs/models/MODEL_LICENSE_AUDIT.md\n自研中英文手写模型仅限个人研究使用，不得再分发或商用。",
            FontSize = 12,
            TextWrapping = TextWrapping.Wrap,
            Opacity = 0.8,
        });

        var dialog = new ContentDialog
        {
            XamlRoot = RootGrid.XamlRoot,
            Title = "设置",
            Content = new ScrollViewer { Content = panel, MaxHeight = 520 },
            CloseButtonText = "关闭",
        };
        await dialog.ShowAsync();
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
                    var pagePaths = pages.ToArray();
                    await RunRecognitionAsync(pagePaths, "OCR Pro PDF");
                }
            }
            catch (Exception ex)
            {
                ViewModel.Report("PDF 导入失败: " + ex.Message);
            }
        }
        else
        {
            await RunRecognitionAsync(new[] { file.Path }, "OCR Pro");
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
        await RunRecognitionAsync(paths, "OCR Pro 批量");
    }

    private void OnDocumentSelected(object sender, SelectionChangedEventArgs e)
    {
        if (sender is not ListView { SelectedItem: DocumentEntry entry }) return;
        try
        {
            ViewModel.OpenDocument(entry.Path);
            UpdatePreview();
            UpdatePageNav();
            RefreshThumbnails();
            UpdateWelcome();
        }
        catch (Exception ex)
        {
            ViewModel.Report("加载失败: " + ex.Message);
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
