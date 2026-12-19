using Microsoft.UI.Xaml;
using Microsoft.UI.Xaml.Controls;
using OCRPro.App.ViewModels;
using Windows.Storage.Pickers;
using WinRT.Interop;

namespace OCRPro.App;

public sealed partial class MainWindow : Window
{
    public MainViewModel ViewModel { get; } = new();

    public MainWindow()
    {
        InitializeComponent();
        Title = "OCR Pro";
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
        ViewModel.Report($"正在识别 {file.Name} …");
        var path = file.Path;
        await Task.Run(() => ViewModel.RecognizeImage(path));
    }

    private void OnDocumentSelected(object sender, SelectionChangedEventArgs e)
    {
        if (sender is ListBox { SelectedItem: string path })
        {
            try { ViewModel.OpenDocument(path); }
            catch (Exception ex) { ViewModel.Report("加载失败: " + ex.Message); }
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
        }
    }

    private void OnSave(object sender, RoutedEventArgs e) => ViewModel.Save();

    private void OnUndo(object sender, RoutedEventArgs e) => ViewModel.Undo();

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
