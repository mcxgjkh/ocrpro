using OCRPro.Core.Native;

namespace OCRPro.Core.Services;

/// <summary>Counters returned when applying formula recognition to an ODM document.</summary>
public readonly record struct FormulaApplyCounts(int Candidates, int Recognized, int Failed, int NoImage);

/// <summary>
/// Managed wrapper around the native formula recognizer (RapidLaTeXOCR ONNX:
/// image_resizer + encoder + decoder + tokenizer). Model files stay local in
/// <c>OCRProData/Models/Formula/rapid-latex-ocr/0.0.9</c>. Recognition failures throw
/// with the native error; the caller must keep the original image evidence and never
/// invent a formula.
/// </summary>
public sealed class FormulaRecognizerService : IDisposable
{
    private IntPtr _handle;

    public FormulaRecognizerService(string modelDir, string provider = "cpu", bool allowCpuFallback = true)
    {
        if (string.IsNullOrWhiteSpace(modelDir))
        {
            throw new ArgumentException("modelDir is required", nameof(modelDir));
        }
        _handle = NativeMethods.ocrpro_formula_recognizer_create(modelDir, provider, allowCpuFallback ? 1 : 0);
        if (_handle == IntPtr.Zero)
        {
            throw new InvalidOperationException($"公式识别器初始化失败: {NativeMethods.LastError}");
        }
    }

    internal IntPtr Handle => _handle;

    /// <summary>
    /// Recognizes a cropped formula image (interleaved 8-bit pixels, channels 1/3/4).
    /// Returns the LaTeX string; <paramref name="confidence"/> receives the mean top-1
    /// probability (0..1).
    /// </summary>
    public string Recognize(byte[] pixels, int width, int height, int channels, out double confidence)
    {
        if (_handle == IntPtr.Zero) throw new ObjectDisposedException(nameof(FormulaRecognizerService));
        var ptr = NativeMethods.ocrpro_formula_recognize_rgb(
            _handle, pixels, width, height, channels, out confidence);
        if (ptr == IntPtr.Zero)
        {
            throw new InvalidOperationException($"公式未识别: {NativeMethods.LastError}");
        }
        return NativeMethods.PtrToUtf8AndFree(ptr);
    }

    public void Dispose()
    {
        if (_handle == IntPtr.Zero) return;
        NativeMethods.ocrpro_formula_recognizer_destroy(_handle);
        _handle = IntPtr.Zero;
    }
}
