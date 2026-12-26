using Microsoft.UI.Xaml.Data;
using Microsoft.UI.Xaml.Media;

namespace OCRPro.App.Converters;

/// <summary>App-wide effective dark flag so XAML converters can match the active theme.</summary>
public static class ThemeState
{
    public static bool IsDark { get; set; }
}

/// <summary>Yellow background for nodes that need review (theme-aware); never used for selection.</summary>
public sealed class ReviewToBrushConverter : IValueConverter
{
    private static readonly SolidColorBrush LightReview = new(Microsoft.UI.ColorHelper.FromArgb(255, 0xF7, 0xE6, 0xA7));
    private static readonly SolidColorBrush DarkReview = new(Microsoft.UI.ColorHelper.FromArgb(255, 0x5A, 0x4B, 0x24));
    private static readonly SolidColorBrush Transparent = new(Microsoft.UI.ColorHelper.FromArgb(0, 0, 0, 0));

    public object Convert(object value, Type targetType, object parameter, string language) =>
        value is true ? (ThemeState.IsDark ? DarkReview : LightReview) : Transparent;

    public object ConvertBack(object value, Type targetType, object parameter, string language) =>
        throw new NotSupportedException();
}
