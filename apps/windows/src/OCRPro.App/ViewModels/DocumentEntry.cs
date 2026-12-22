namespace OCRPro.App.ViewModels;

/// <summary>Left-panel document list item: friendly name + metadata, full path kept for loading.</summary>
public sealed class DocumentEntry
{
    public string Path { get; init; } = "";
    public string Name { get; init; } = "";
    public string Meta { get; init; } = "";
    public override string ToString() => Name;
}
