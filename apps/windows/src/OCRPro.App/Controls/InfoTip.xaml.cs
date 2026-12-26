using Microsoft.UI.Xaml;
using Microsoft.UI.Xaml.Controls;
using Microsoft.UI.Xaml.Controls.Primitives;
using Microsoft.UI.Xaml.Input;
using OCRPro.App.Converters;
using Windows.Foundation;

namespace OCRPro.App.Controls;

/// <summary>
/// Instant custom info bubble: opens immediately on mouse hover, closes immediately on pointer
/// exit, and toggles on click/tap (light-dismissed when clicking elsewhere). Replaces the
/// system ToolTip whose ~1 s open/close delays felt laggy.
/// </summary>
public sealed partial class InfoTip : UserControl
{
    public static readonly DependencyProperty TextProperty = DependencyProperty.Register(
        nameof(Text), typeof(string), typeof(InfoTip),
        new PropertyMetadata("", OnTextChanged));

    private bool _pinned;
    private long _closedTick = -1000;

    public InfoTip()
    {
        InitializeComponent();
        VerticalAlignment = VerticalAlignment.Center;
    }

    public string Text
    {
        get => (string)GetValue(TextProperty);
        set => SetValue(TextProperty, value);
    }

    private static void OnTextChanged(DependencyObject d, DependencyPropertyChangedEventArgs e)
    {
        if (d is InfoTip tip)
        {
            tip.TipTextBlock.Text = e.NewValue as string ?? "";
        }
    }

    private void OnPointerEntered(object sender, PointerRoutedEventArgs e)
    {
        // Hover reveals immediately for mouse/pen; touch opens on click/tap instead.
        if (!string.Equals(e.Pointer.PointerDeviceType.ToString(), "Touch", StringComparison.Ordinal))
        {
            ShowTip();
        }
    }

    private void OnPointerExited(object sender, PointerRoutedEventArgs e)
    {
        if (!_pinned)
        {
            HideTip();
        }
    }

    private void OnClick(object sender, RoutedEventArgs e)
    {
        // Clicking the button tap while its popup is open first light-dismisses the popup and
        // then delivers Click; treat that as "close" instead of immediately reopening.
        if (Environment.TickCount64 - _closedTick < 250)
        {
            _closedTick = -1000;
            _pinned = false;
            return;
        }
        if (TipPopup.IsOpen)
        {
            _pinned = false;
            HideTip();
            return;
        }
        _pinned = true;
        ShowTip();
    }

    private void OnPopupOpened(object? sender, object e)
    {
    }

    private void OnPopupClosed(object? sender, object e)
    {
        _closedTick = Environment.TickCount64;
        _pinned = false;
    }

    private void ShowTip()
    {
        if (string.IsNullOrWhiteSpace(TipTextBlock.Text) || XamlRoot is null)
        {
            return;
        }
        TipPopup.XamlRoot = XamlRoot;
        TipCard.RequestedTheme = ThemeState.IsDark ? ElementTheme.Dark : ElementTheme.Light;
        TipCard.Measure(new Size(300, double.PositiveInfinity));
        var width = Math.Min(300, TipCard.DesiredSize.Width);
        var height = TipCard.DesiredSize.Height;
        if (width <= 0) width = 180;
        if (height <= 0) height = 36;

        var origin = TipButton.TransformToVisual(null).TransformPoint(new Point(0, 0));
        var rootWidth = XamlRoot.Size.Width;
        var rootHeight = XamlRoot.Size.Height;
        var x = origin.X + TipButton.ActualWidth / 2 - width / 2;
        x = Math.Clamp(x, 8, Math.Max(8, rootWidth - width - 8));
        var y = origin.Y + TipButton.ActualHeight + 6;
        if (y + height > rootHeight - 8)
        {
            y = Math.Max(8, origin.Y - height - 6);
        }
        TipPopup.HorizontalOffset = x;
        TipPopup.VerticalOffset = y;
        TipPopup.IsOpen = true;
    }

    private void HideTip()
    {
        if (TipPopup.IsOpen)
        {
            TipPopup.IsOpen = false;
        }
    }
}
