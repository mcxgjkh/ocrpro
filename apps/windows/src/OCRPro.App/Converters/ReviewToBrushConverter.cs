using Microsoft.UI.Xaml.Data;
using Microsoft.UI.Xaml.Media;

namespace OCRPro.App.Converters;

/// <summary>Yellow background for nodes that need review; original markers use a distinct label.</summary>
public sealed class ReviewToBrushConverter : IValueConverter
{
    private static readonly SolidColorBrush ReviewBrush = new(Microsoft.UI.ColorHelper.FromArgb(255, 255, 243, 196));
    private static readonly SolidColorBrush NormalBrush = new(Microsoft.UI.ColorHelper.FromArgb(0, 255, 255, 255));

    public object Convert(object value, Type targetType, object parameter, string language) =>
        value is true ? ReviewBrush : NormalBrush;

    public object ConvertBack(object value, Type targetType, object parameter, string language) =>
        throw new NotSupportedException();
}
