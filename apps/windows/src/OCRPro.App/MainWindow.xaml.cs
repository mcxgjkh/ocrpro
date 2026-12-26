using System.Diagnostics;
using System.Runtime.InteropServices;
using System.Text;
using Path = System.IO.Path;
using Microsoft.UI.Windowing;
using Microsoft.UI.Xaml;
using Microsoft.UI.Xaml.Controls;
using Microsoft.UI.Xaml.Input;
using Microsoft.UI.Xaml.Media;
using Microsoft.UI.Xaml.Media.Imaging;
using Microsoft.UI.Xaml.Shapes;
using OCRPro.App.Converters;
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
    private double _leftPreferredWidth = 248;
    private double _rightPreferredWidth = 360;
    private bool _syncingSwitches;
    private bool _syncingDocumentSelection;
    private bool _syncingNodeSelection;
    private const double MinWindowWidth = 900;
    private const double MinWindowHeight = 580;
    private readonly Windows.UI.ViewManagement.UISettings _uiSettings = new();
    private string _settingsSection = "appearance";
    private IntPtr _hwnd;
    private SubclassProc? _minSizeProc;
    private const uint WmGetMinMaxInfo = 0x0024;
    private static readonly UIntPtr MinSizeSubclassId = new(101);

    [UnmanagedFunctionPointer(CallingConvention.Winapi)]
    private delegate IntPtr SubclassProc(IntPtr hWnd, uint uMsg, IntPtr wParam, IntPtr lParam,
        UIntPtr uIdSubclass, UIntPtr dwRefData);

    [StructLayout(LayoutKind.Sequential)]
    private struct NativePoint
    {
        public int X;
        public int Y;
    }

    [StructLayout(LayoutKind.Sequential)]
    private struct MinMaxInfo
    {
        public NativePoint Reserved;
        public NativePoint MaxSize;
        public NativePoint MaxPosition;
        public NativePoint MinTrackSize;
        public NativePoint MaxTrackSize;
    }

    [DllImport("user32.dll")]
    private static extern uint GetDpiForWindow(IntPtr hwnd);

    [DllImport("comctl32.dll", SetLastError = true)]
    private static extern bool SetWindowSubclass(IntPtr hWnd, SubclassProc pfnSubclass,
        UIntPtr uIdSubclass, UIntPtr dwRefData);

    [DllImport("comctl32.dll", SetLastError = true)]
    private static extern bool RemoveWindowSubclass(IntPtr hWnd, SubclassProc pfnSubclass,
        UIntPtr uIdSubclass);

    [DllImport("comctl32.dll")]
    private static extern IntPtr DefSubclassProc(IntPtr hWnd, uint uMsg, IntPtr wParam, IntPtr lParam);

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
        foreach (var sw in new[] { FollowSystemSwitch, DarkModeSwitch, AutoSaveSwitch, ClearReviewSwitch })
        {
            sw.OnContent = "";
            sw.OffContent = "";
        }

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
        RootGrid.SizeChanged += (_, e) =>
        {
            ApplyResponsiveLayout(e.NewSize.Width);
            UpdateTitleBarLayout();
        };
        RootGrid.Loaded += (_, _) =>
        {
            UpdateTitleBarLayout();
            ApplyResponsiveLayout(RootGrid.ActualWidth);
            UpdateEmptyHint();
            UpdatePageNav();
            ApplyTheme();
            UpdateWelcome();
            RefreshThumbnails();
            if (RootGrid.XamlRoot is not null)
            {
                RootGrid.XamlRoot.Changed += (_, _) => UpdateTitleBarLayout();
            }
        };
        SetupTitleBar();
        AttachMinSizeHook();
        InitializeWindowBounds();
        // Ctrl+wheel (and touch pinch) zoom inside the page preview.
        PreviewScroller.AddHandler(UIElement.PointerWheelChangedEvent,
            new PointerEventHandler(OnPreviewPointerWheel), true);
        // Tap on the page image locates the OCR text region under the pointer.
        PageSurface.Tapped += OnPageSurfaceTapped;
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
        var hasDoc = ViewModel.HasDocument;
        WelcomePanel.Visibility = hasDoc ? Visibility.Collapsed : Visibility.Visible;
        PreviewBorder.Visibility = hasDoc ? Visibility.Visible : Visibility.Collapsed;
        ThumbnailScroller.Visibility = hasDoc && _thumbBorders.Count > 1 ? Visibility.Visible : Visibility.Collapsed;
        PagerBar.Visibility = hasDoc ? Visibility.Visible : Visibility.Collapsed;
        ApplyResponsiveLayout(RootGrid.ActualWidth);
        UpdatePageNav();
    }

    private bool SystemPrefersDark()
    {
        try
        {
            var bg = _uiSettings.GetColorValue(Windows.UI.ViewManagement.UIColorType.Background);
            return (bg.R + bg.G + bg.B) < 384;
        }
        catch
        {
            return false;
        }
    }

    private bool IsDarkEffective() =>
        ViewModel.FollowSystem ? SystemPrefersDark() : ViewModel.Theme == "dark";

    private void ApplyTheme()
    {
        var dark = IsDarkEffective();
        ThemeState.IsDark = dark;
        RootGrid.RequestedTheme = dark ? ElementTheme.Dark : ElementTheme.Light;
        _thumbKey = "";
        UpdatePreview();
        RefreshThumbnails();
        SyncSettingsControls();
        UpdateTitleBarColors();
        UpdateSettingsNavStyles();
    }

    // ---------------- Desktop settings sections ----------------

    private void OnSettingsNavAppearance(object sender, RoutedEventArgs e) => ShowSettingsSection("appearance");

    private void OnSettingsNavRecognition(object sender, RoutedEventArgs e) => ShowSettingsSection("recognition");

    private void OnSettingsNavData(object sender, RoutedEventArgs e) => ShowSettingsSection("data");

    private void OnSettingsNavAbout(object sender, RoutedEventArgs e) => ShowSettingsSection("about");

    private void ShowSettingsSection(string section)
    {
        _settingsSection = section switch
        {
            "recognition" or "data" or "about" => section,
            _ => "appearance",
        };
        SettingsSectionAppearance.Visibility = _settingsSection == "appearance" ? Visibility.Visible : Visibility.Collapsed;
        SettingsSectionRecognition.Visibility = _settingsSection == "recognition" ? Visibility.Visible : Visibility.Collapsed;
        SettingsSectionData.Visibility = _settingsSection == "data" ? Visibility.Visible : Visibility.Collapsed;
        SettingsSectionAbout.Visibility = _settingsSection == "about" ? Visibility.Visible : Visibility.Collapsed;
        SettingsSectionTitle.Text = _settingsSection switch
        {
            "recognition" => "识别与保存",
            "data" => "数据与诊断",
            "about" => "关于",
            _ => "外观",
        };
        UpdateSettingsNavStyles();
    }

    private void UpdateSettingsNavStyles()
    {
        if (NavAppearance is null) return;
        StyleSettingsNav(NavAppearance, _settingsSection == "appearance");
        StyleSettingsNav(NavRecognition, _settingsSection == "recognition");
        StyleSettingsNav(NavData, _settingsSection == "data");
        StyleSettingsNav(NavAbout, _settingsSection == "about");
    }

    private void StyleSettingsNav(Button button, bool selected)
    {
        var dark = IsDarkEffective();
        button.Background = selected
            ? new SolidColorBrush(dark
                ? Windows.UI.Color.FromArgb(255, 0x2A, 0x40, 0x34)
                : Windows.UI.Color.FromArgb(255, 0xE5, 0xF0, 0xEA))
            : new SolidColorBrush(Windows.UI.Color.FromArgb(0, 0, 0, 0));
        button.Foreground = selected
            ? new SolidColorBrush(dark
                ? Windows.UI.Color.FromArgb(255, 0x8D, 0xC3, 0xA7)
                : Windows.UI.Color.FromArgb(255, 0x23, 0x55, 0x43))
            : new SolidColorBrush(dark
                ? Windows.UI.Color.FromArgb(255, 0xEE, 0xF1, 0xEC)
                : Windows.UI.Color.FromArgb(255, 0x20, 0x2B, 0x26));
    }

    private void SetTheme(string theme)
    {
        ViewModel.SetTheme(theme);
        ApplyTheme();
    }

    private void SyncSettingsControls()
    {
        if (FollowSystemSwitch is null) return;
        _syncingSwitches = true;
        try
        {
            FollowSystemSwitch.IsOn = ViewModel.FollowSystem;
            DarkModeSwitch.IsOn = ViewModel.Theme == "dark";
            DarkModeSwitch.IsEnabled = !ViewModel.FollowSystem;
            AutoSaveSwitch.IsOn = ViewModel.AutoSaveEnabled;
            ClearReviewSwitch.IsOn = ViewModel.ExportClearReview;
        }
        finally
        {
            _syncingSwitches = false;
        }
    }

    private ContentDialog ThemedDialog(string title, object content, string closeText = "关闭")
    {
        var dark = IsDarkEffective();
        return new ContentDialog
        {
            XamlRoot = RootGrid.XamlRoot,
            RequestedTheme = dark ? ElementTheme.Dark : ElementTheme.Light,
            Background = new SolidColorBrush(dark
                ? Windows.UI.Color.FromArgb(255, 0x20, 0x26, 0x22)
                : Windows.UI.Color.FromArgb(255, 0xFF, 0xFF, 0xFF)),
            Title = title,
            Content = content,
            CloseButtonText = closeText,
        };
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
            RequestedTheme = RootGrid.RequestedTheme,
            Background = new SolidColorBrush(IsDarkEffective()
                ? Windows.UI.Color.FromArgb(255, 0x20, 0x26, 0x22)
                : Windows.UI.Color.FromArgb(255, 0xFF, 0xFF, 0xFF)),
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
        var accent = AccentColor();
        var warm = WarmColor();
        var neutral = SecondaryColor();
        foreach (var node in ViewModel.Nodes)
        {
            if (node.PageIndex != ViewModel.PreviewPageIndex) continue;
            var selected = ReferenceEquals(node, ViewModel.SelectedNode);
            var strokeColor = selected ? accent : (node.IsHighlighted ? warm : neutral);
            var rect = new Rectangle
            {
                Width = Math.Max(1, node.Width),
                Height = Math.Max(1, node.Height),
                StrokeThickness = selected ? 4 : (node.IsHighlighted ? 2 : 1.2),
                Stroke = new SolidColorBrush(strokeColor)
                {
                    Opacity = selected || node.IsHighlighted ? 1.0 : 0.5,
                },
                // Transparent fill makes every region hit-testable so a tap selects its text.
                Fill = selected
                    ? new SolidColorBrush(accent) { Opacity = 0.14 }
                    : new SolidColorBrush(Windows.UI.Color.FromArgb(0, 0, 0, 0)),
            };
            var captured = node;
            rect.Tapped += (_, args) =>
            {
                args.Handled = true;
                SelectNodeFromCanvas(captured);
            };
            Canvas.SetLeft(rect, node.X);
            Canvas.SetTop(rect, node.Y);
            OverlayCanvas.Children.Add(rect);
        }
    }

    private Windows.UI.Color SecondaryColor() => ViewModel.Theme == "dark"
        ? Windows.UI.Color.FromArgb(255, 0x92, 0xA4, 0x99)
        : Windows.UI.Color.FromArgb(255, 0x5E, 0x6B, 0x63);

    /// <summary>Selects a node tapped on the page image and reveals it in the text list.</summary>
    private void SelectNodeFromCanvas(NodeItem node)
    {
        ViewModel.SelectNode(node);
        UpdatePreview();
        UpdatePageNav();
        _syncingNodeSelection = true;
        try
        {
            NodeList.SelectedItem = node;
            NodeList.ScrollIntoView(node);
        }
        finally
        {
            _syncingNodeSelection = false;
        }
    }

    private void OnPageSurfaceTapped(object sender, TappedRoutedEventArgs e)
    {
        var point = e.GetPosition(PageSurface);
        var page = ViewModel.PreviewPageIndex;
        NodeItem? hit = null;
        var bestArea = double.MaxValue;
        NodeItem? nearest = null;
        var bestDistance = double.MaxValue;
        foreach (var node in ViewModel.CurrentPageNodes)
        {
            if (node.PageIndex != page) continue;
            var inside = point.X >= node.X - 6 && point.X <= node.X + node.Width + 6
                         && point.Y >= node.Y - 6 && point.Y <= node.Y + node.Height + 6;
            if (inside)
            {
                var area = node.Width * node.Height;
                if (area < bestArea)
                {
                    bestArea = area;
                    hit = node;
                }
            }
            else
            {
                var cx = node.X + node.Width / 2;
                var cy = node.Y + node.Height / 2;
                var d = Math.Sqrt((point.X - cx) * (point.X - cx) + (point.Y - cy) * (point.Y - cy));
                if (d < bestDistance)
                {
                    bestDistance = d;
                    nearest = node;
                }
            }
        }
        var target = hit ?? (bestDistance < Math.Max(120, ViewModel.PageWidth * 0.06) ? nearest : null);
        if (target is not null)
        {
            SelectNodeFromCanvas(target);
            e.Handled = true;
        }
    }

    // ---------------- Responsive three-column layout (plan §13.3) ----------------

    private void ApplyResponsiveLayout(double width)
    {
        if (width <= 0) return;
        var hasDoc = ViewModel.HasDocument;
        if (hasDoc)
        {
            // Three columns always; shrink proportionally in windowed mode instead of hiding controls.
            var left = Math.Clamp(_leftPreferredWidth, 196, 300);
            var right = Math.Clamp(_rightPreferredWidth, 290, 420);
            if (width < 1120)
            {
                left = Math.Clamp(width * 0.22, 190, 252);
                right = Math.Clamp(width * 0.34, 280, 360);
            }
            if (width < left + right + 380)
            {
                right = Math.Clamp(width - left - 380, 260, right);
            }
            SetColumn(LeftPanel, LeftColumn, LeftSplitter, left, true);
            SetColumn(RightPanel, RightColumn, RightSplitter, right, true);
        }
        else
        {
            // No document yet: library + single wide workspace, no empty inspector column.
            SetColumn(LeftPanel, LeftColumn, LeftSplitter, Math.Clamp(width * 0.22, 200, 252), true);
            SetColumn(RightPanel, RightColumn, RightSplitter, 0, false);
        }
    }

    // ---------------- Custom window chrome (extended title bar) ----------------

    private void SetupTitleBar()
    {
        try
        {
            ExtendsContentIntoTitleBar = true;
            SetTitleBar(TitleBarRoot);
            UpdateTitleBarColors();
            UpdateTitleBarLayout();
        }
        catch
        {
            // Fall back to the system title bar if custom chrome is unavailable.
        }
    }

    private double WindowScale()
    {
        try
        {
            if (RootGrid.XamlRoot is not null) return RootGrid.XamlRoot.RasterizationScale;
        }
        catch
        {
        }
        try
        {
            var dpi = GetDpiForWindow(WindowNative.GetWindowHandle(this));
            if (dpi > 0) return dpi / 96.0;
        }
        catch
        {
        }
        return 1.0;
    }

    private void InitializeWindowBounds()
    {
        try
        {
            var scale = WindowScale();
            var area = DisplayArea.GetFromWindowId(AppWindow.Id, DisplayAreaFallback.Primary);
            var work = area.WorkArea;
            var w = (int)Math.Min(Math.Round(1240 * scale), Math.Round(work.Width * 0.92));
            var h = (int)Math.Min(Math.Round(800 * scale), Math.Round(work.Height * 0.92));
            w = Math.Max(w, (int)Math.Round(MinWindowWidth * scale));
            h = Math.Max(h, (int)Math.Round(MinWindowHeight * scale));
            var x = work.X + (work.Width - w) / 2;
            var y = work.Y + (work.Height - h) / 2;
            AppWindow.MoveAndResize(new Windows.Graphics.RectInt32(x, y, w, h));
        }
        catch
        {
            // Keep the default placement if the display area is unavailable.
        }
    }

    /// <summary>
    /// Enforces the minimum window size through WM_GETMINMAXINFO (the same mechanism the
    /// Win32 shell uses). Unlike calling AppWindow.Resize from SizeChanged, this never
    /// fights the resize loop, so shrinking the window cannot flicker.
    /// </summary>
    private void AttachMinSizeHook()
    {
        try
        {
            _hwnd = WindowNative.GetWindowHandle(this);
            if (_hwnd == IntPtr.Zero) return;
            _minSizeProc = MinSizeSubclassProc;
            SetWindowSubclass(_hwnd, _minSizeProc, MinSizeSubclassId, UIntPtr.Zero);
            Closed += (_, _) =>
            {
                try
                {
                    if (_hwnd != IntPtr.Zero && _minSizeProc is not null)
                    {
                        RemoveWindowSubclass(_hwnd, _minSizeProc, MinSizeSubclassId);
                    }
                }
                catch
                {
                }
            };
        }
        catch
        {
            // Layout still degrades gracefully without the hook.
        }
    }

    private IntPtr MinSizeSubclassProc(IntPtr hWnd, uint uMsg, IntPtr wParam, IntPtr lParam,
        UIntPtr uIdSubclass, UIntPtr dwRefData)
    {
        if (uMsg == WmGetMinMaxInfo && lParam != IntPtr.Zero)
        {
            try
            {
                var info = Marshal.PtrToStructure<MinMaxInfo>(lParam);
                var dpi = GetDpiForWindow(hWnd);
                var scale = dpi > 0 ? dpi / 96.0 : 1.0;
                var minW = (int)Math.Round(MinWindowWidth * scale);
                var minH = (int)Math.Round(MinWindowHeight * scale);
                if (info.MinTrackSize.X < minW) info.MinTrackSize.X = minW;
                if (info.MinTrackSize.Y < minH) info.MinTrackSize.Y = minH;
                Marshal.StructureToPtr(info, lParam, false);
            }
            catch
            {
            }
        }
        return DefSubclassProc(hWnd, uMsg, wParam, lParam);
    }

    private void UpdateTitleBarLayout()
    {
        if (TopBarActions is null) return;
        try
        {
            var scale = WindowScale();
            var inset = AppWindow.TitleBar.RightInset / Math.Max(0.5, scale);
            TopBarActions.Margin = new Thickness(0, 0, Math.Max(12, inset + 4), 0);
        }
        catch
        {
            TopBarActions.Margin = new Thickness(0, 0, 146, 0);
        }
    }

    private void UpdateTitleBarColors()
    {
        try
        {
            var tb = AppWindow.TitleBar;
            var dark = IsDarkEffective();
            var fg = dark ? Windows.UI.Color.FromArgb(255, 0xEE, 0xF1, 0xEC)
                          : Windows.UI.Color.FromArgb(255, 0x20, 0x2B, 0x26);
            var inactive = dark ? Windows.UI.Color.FromArgb(255, 0x87, 0x93, 0x8A)
                                : Windows.UI.Color.FromArgb(255, 0x8A, 0x94, 0x8D);
            tb.ButtonBackgroundColor = Windows.UI.Color.FromArgb(0, 0, 0, 0);
            tb.ButtonInactiveBackgroundColor = Windows.UI.Color.FromArgb(0, 0, 0, 0);
            tb.ButtonForegroundColor = fg;
            tb.ButtonHoverForegroundColor = fg;
            tb.ButtonPressedForegroundColor = fg;
            tb.ButtonInactiveForegroundColor = inactive;
            tb.ButtonHoverBackgroundColor = dark
                ? Windows.UI.Color.FromArgb(255, 0x2A, 0x33, 0x2D)
                : Windows.UI.Color.FromArgb(255, 0xE9, 0xEC, 0xE6);
            tb.ButtonPressedBackgroundColor = dark
                ? Windows.UI.Color.FromArgb(255, 0x32, 0x3D, 0x36)
                : Windows.UI.Color.FromArgb(255, 0xDF, 0xE4, 0xDC);
        }
        catch
        {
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
            _leftPreferredWidth = Math.Clamp(_dragStartWidth + (x - _dragStartX), 190, 300);
            LeftColumn.Width = new GridLength(_leftPreferredWidth);
        }
        else if (ReferenceEquals(_dragSplitter, RightSplitter))
        {
            _rightPreferredWidth = Math.Clamp(_dragStartWidth - (x - _dragStartX), 280, 420);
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

    private void OnOpenAccelerator(KeyboardAccelerator sender, KeyboardAcceleratorInvokedEventArgs args)
    {
        OnOpenDocument(this, new RoutedEventArgs());
        args.Handled = true;
    }

    private void OnNewAccelerator(KeyboardAccelerator sender, KeyboardAcceleratorInvokedEventArgs args)
    {
        OnNewDocument(this, new RoutedEventArgs());
        args.Handled = true;
    }

    private void OnNewDocument(object sender, RoutedEventArgs e)
    {
        ViewModel.NewDocument();
        _syncingDocumentSelection = true;
        try
        {
            DocumentList.SelectedItem = null;
        }
        finally
        {
            _syncingDocumentSelection = false;
        }
        UpdatePreview();
        UpdatePageNav();
        RefreshThumbnails();
        UpdateWelcome();
        try
        {
            PreviewScroller.ChangeView(0, 0, 1.0f, true);
        }
        catch
        {
        }
    }

    private void SyncDocumentSelection()
    {
        _syncingDocumentSelection = true;
        try
        {
            var current = ViewModel.CurrentDocumentPath;
            DocumentList.SelectedItem = current is null
                ? null
                : ViewModel.Documents.FirstOrDefault(d => string.Equals(d.Path, current, StringComparison.OrdinalIgnoreCase));
        }
        finally
        {
            _syncingDocumentSelection = false;
        }
    }

    private void OnSearchAccelerator(KeyboardAccelerator sender, KeyboardAcceleratorInvokedEventArgs args)
    {
        SearchBox.Focus(FocusState.Programmatic);
        SearchBox.SelectAll();
        args.Handled = true;
    }

    private void OnEscapeAccelerator(KeyboardAccelerator sender, KeyboardAcceleratorInvokedEventArgs args)
    {
        if (SettingsOverlay.Visibility == Visibility.Visible || ModelOverlay.Visibility == Visibility.Visible)
        {
            SettingsOverlay.Visibility = Visibility.Collapsed;
            ModelOverlay.Visibility = Visibility.Collapsed;
            args.Handled = true;
            return;
        }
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
        SettingsOverlay.Visibility = Visibility.Collapsed;
        ModelOverlay.Visibility = Visibility.Visible;
        ModelRadio0.IsChecked = ViewModel.CurrentModelMode == 0;
        ModelRadio1.IsChecked = ViewModel.CurrentModelMode == 1;
        ModelRadio2.IsChecked = ViewModel.CurrentModelMode == 2;
        var modes = new[] { 0, 1, 2 };
        var statuses = new[] { ModelStatus0, ModelStatus1, ModelStatus2 };
        for (var i = 0; i < modes.Length; i++)
        {
            var ok = ViewModel.IsModelAvailable(modes[i]);
            statuses[i].Text = ok
                ? i switch
                {
                    0 => "可用 · 印刷体与一般手写",
                    1 => "可用 · 仅手写 · 官方 test CER 0.293（实验）",
                    _ => "可用 · 仅英文手写 · 官方 test CER 0.374（实验）",
                }
                : "未找到模型文件";
            statuses[i].Foreground = new SolidColorBrush(ok ? AccentColor() : WarmColor());
            (i switch { 0 => ModelRadio0, 1 => ModelRadio1, _ => ModelRadio2 }).IsEnabled = ok;
        }
    }

    private void OnSettingsClick(object sender, RoutedEventArgs e)
    {
        ModelOverlay.Visibility = Visibility.Collapsed;
        SettingsOverlay.Visibility = Visibility.Visible;
        ShowSettingsSection(_settingsSection);
        SyncSettingsControls();
    }

    private void OnCloseOverlay(object sender, RoutedEventArgs e)
    {
        SettingsOverlay.Visibility = Visibility.Collapsed;
        ModelOverlay.Visibility = Visibility.Collapsed;
    }

    private void OnFollowSystemToggled(object sender, RoutedEventArgs e)
    {
        if (_syncingSwitches) return;
        ViewModel.SetFollowSystem(FollowSystemSwitch.IsOn);
        ApplyTheme();
    }

    private void OnDarkModeToggled(object sender, RoutedEventArgs e)
    {
        if (_syncingSwitches) return;
        ViewModel.SetTheme(DarkModeSwitch.IsOn ? "dark" : "light");
        ApplyTheme();
    }

    private void OnAutoSaveToggled(object sender, RoutedEventArgs e)
    {
        if (_syncingSwitches) return;
        ViewModel.SetAutoSave(AutoSaveSwitch.IsOn);
    }

    private void OnClearReviewToggled(object sender, RoutedEventArgs e)
    {
        if (_syncingSwitches) return;
        ViewModel.SetExportClearReview(ClearReviewSwitch.IsOn);
    }

    private void OnApplyModel(object sender, RoutedEventArgs e)
    {
        var chosen = ModelRadio0.IsChecked == true ? 0 : ModelRadio1.IsChecked == true ? 1 : 2;
        ViewModel.SetModelMode(chosen);
        OnCloseOverlay(sender, e);
    }

    private void OnOpenDataFolder(object sender, RoutedEventArgs e) => OpenFolder(ViewModel.DataRoot);

    private async void OnDiagnosticsClick(object sender, RoutedEventArgs e)
    {
        var crashPath = Path.Combine(
            Environment.GetFolderPath(Environment.SpecialFolder.LocalApplicationData), "OCRPro", "logs", "crash.log");
        var text = "暂无崩溃记录。";
        try
        {
            if (File.Exists(crashPath))
            {
                text = File.ReadAllText(crashPath);
                if (text.Length > 20000) text = text[^20000..];
            }
        }
        catch
        {
        }
        var box = new TextBox
        {
            Text = text,
            IsReadOnly = true,
            AcceptsReturn = true,
            TextWrapping = TextWrapping.Wrap,
            FontFamily = new Microsoft.UI.Xaml.Media.FontFamily("Consolas"),
            FontSize = 11,
            MinWidth = 460,
            MaxHeight = 320,
        };
        var dialog = ThemedDialog("诊断日志（仅保存在本机，不会上传）", box);
        await dialog.ShowAsync();
    }

    private async void OnLicenseClick(object sender, RoutedEventArgs e)
    {
        var text = new TextBlock
        {
            Text = "代码许可：GNU AGPL-3.0-only\n\n" +
                   "第三方组件：AndroidX / Compose / WinUI / .NET / ONNX Runtime 等见仓库 LICENSES.md。\n\n" +
                   "模型许可：\n" +
                   "· PP-OCRv4/v5/v6：Apache-2.0\n" +
                   "· 自研中/英文手写模型：仅限个人研究使用，底层 CASIA-HWDB 学术协议 / IAM 非商业许可仍适用，不得再分发或商用。\n" +
                   "· 公式 / 版面模型：暂未公开分发。",
            TextWrapping = TextWrapping.Wrap,
            FontSize = 12,
            LineHeight = 19,
        };
        var dialog = ThemedDialog("许可信息", new ScrollViewer { Content = text, MaxHeight = 320 });
        await dialog.ShowAsync();
    }

    private void OnThemeToggle(object sender, RoutedEventArgs e)
    {
        var wasDark = IsDarkEffective();
        if (ViewModel.FollowSystem) ViewModel.SetFollowSystem(false);
        ViewModel.SetTheme(wasDark ? "light" : "dark");
        ApplyTheme();
    }

    // ---------------- Document / import / edit handlers ----------------

    private void OnNewWindow(object sender, RoutedEventArgs e)
    {
        new MainWindow().Activate();
    }

    private void OnOpenDocument(object sender, RoutedEventArgs e)
    {
        _ = OpenDocumentAsync();
    }

    private async Task OpenDocumentAsync()
    {
        var picker = new FileOpenPicker();
        picker.FileTypeFilter.Add(".json");
        InitializeWithWindow.Initialize(picker, WindowNative.GetWindowHandle(this));
        var file = await picker.PickSingleFileAsync();
        if (file is null) return;
        try
        {
            ViewModel.OpenDocument(file.Path);
            SyncDocumentSelection();
            UpdatePreview();
            RefreshThumbnails();
            UpdateWelcome();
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
        var stem = Path.GetFileNameWithoutExtension(file.Name);
        if (string.IsNullOrWhiteSpace(stem)) stem = "导入文档";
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
                    if (pages.Count == 0)
                    {
                        ViewModel.Report("PDF 导入失败：未能渲染任何页面。");
                        return;
                    }
                    await RunRecognitionAsync(pages.ToArray(), stem);
                }
            }
            catch (Exception ex)
            {
                ViewModel.Report("PDF 导入失败: " + ex.Message);
            }
        }
        else
        {
            await RunRecognitionAsync(new[] { file.Path }, stem);
        }
        SyncDocumentSelection();
        UpdatePreview();
        RefreshThumbnails();
        UpdateWelcome();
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
        var title = "批量导入 " + DateTime.Now.ToString("MM-dd HHmm");
        await RunRecognitionAsync(paths, title);
        SyncDocumentSelection();
    }

    private void OnDocumentSelected(object sender, SelectionChangedEventArgs e)
    {
        if (_syncingDocumentSelection) return;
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
        if (_syncingNodeSelection) return;
        if (sender is ListView { SelectedItem: NodeItem item })
        {
            ViewModel.SelectNode(item);
            UpdatePreview();
            UpdatePageNav();
            ScrollPreviewToNode(item);
        }
    }

    /// <summary>Brings the selected OCR region into the visible part of the page preview.</summary>
    private void ScrollPreviewToNode(NodeItem node)
    {
        try
        {
            if (PreviewScroller.ViewportWidth <= 0 || PreviewScroller.ViewportHeight <= 0) return;
            var zoom = PreviewScroller.ZoomFactor;
            var margin = 14.0;
            var targetX = (node.X + node.Width / 2) * zoom + margin - PreviewScroller.ViewportWidth / 2;
            var targetY = (node.Y + node.Height / 2) * zoom + margin - PreviewScroller.ViewportHeight / 2;
            var maxX = Math.Max(0, (ViewModel.PageWidth * zoom + margin * 2) - PreviewScroller.ViewportWidth);
            var maxY = Math.Max(0, (ViewModel.PageHeight * zoom + margin * 2) - PreviewScroller.ViewportHeight);
            targetX = Math.Clamp(targetX, 0, maxX);
            targetY = Math.Clamp(targetY, 0, maxY);
            PreviewScroller.ChangeView(targetX, targetY, null, true);
        }
        catch
        {
            // Scrolling is a convenience only.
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

    private void OnSave(object sender, RoutedEventArgs e)
    {
        ViewModel.Save();
        SyncDocumentSelection();
    }

    private void OnRedo(object sender, RoutedEventArgs e) => ViewModel.Redo();

    private void OnConfirmAll(object sender, RoutedEventArgs e) => ViewModel.ConfirmAllReview();

    private void OnAutosaveTick(object? sender, object e)
    {
        if (ViewModel.AutoSaveEnabled && ViewModel.IsDirty)
        {
            ViewModel.Save();
            SyncDocumentSelection();
        }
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
        if (file is not null) ViewModel.ExportDocx(file.Path, preserveLayout: false, includeReview: !ViewModel.ExportClearReview);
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
