using System.ComponentModel;
using System.Runtime.CompilerServices;
using OCRPro.Core.Models;

namespace OCRPro.App.ViewModels;

public sealed class NodeItem : INotifyPropertyChanged
{
    private string _text;
    private bool _needsReview;
    private bool _confirmed;

    public NodeItem(OdmTextNode node)
    {
        Id = node.Id;
        PageIndex = node.PageIndex;
        X = node.Bbox.X;
        Y = node.Bbox.Y;
        Width = node.Bbox.W;
        Height = node.Bbox.H;
        OriginalText = node.OriginalText;
        Confidence = node.Confidence;
        OriginalHighlighter = node.OriginalHighlighter;
        _text = node.Text;
        _needsReview = node.NeedsReview;
        _confirmed = node.Confirmed;
    }

    public string Id { get; }
    public int PageIndex { get; }
    public double X { get; }
    public double Y { get; }
    public double Width { get; }
    public double Height { get; }
    public string OriginalText { get; }
    public double Confidence { get; }
    public bool OriginalHighlighter { get; }

    public string Text
    {
        get => _text;
        set { if (_text != value) { _text = value; OnPropertyChanged(); } }
    }

    public bool NeedsReview
    {
        get => _needsReview;
        set { if (_needsReview != value) { _needsReview = value; OnPropertyChanged(); OnPropertyChanged(nameof(IsHighlighted)); } }
    }

    public bool Confirmed
    {
        get => _confirmed;
        set { if (_confirmed != value) { _confirmed = value; OnPropertyChanged(); OnPropertyChanged(nameof(IsHighlighted)); } }
    }

    public bool IsHighlighted => NeedsReview && !Confirmed;
    public string ConfidenceLabel => $"置信度 {Confidence:0.00}" + (OriginalHighlighter ? " · 原稿荧光笔" : "");
    public string ReviewBadge => IsHighlighted ? "待复核" : (Confirmed ? "已确认" : "");

    public event PropertyChangedEventHandler? PropertyChanged;
    private void OnPropertyChanged([CallerMemberName] string? name = null) =>
        PropertyChanged?.Invoke(this, new PropertyChangedEventArgs(name));
}
