using System.Runtime.InteropServices;
using OCRPro.Core.Native;

namespace OCRPro.Core.Services;

/// <summary>
/// Native ONNX OCR engine (PP-OCRv4 det + rec) exposed through the C ABI.
/// Requires onnxruntime.dll next to the app or on PATH and model files on disk.
/// </summary>
public sealed class OcrEngineService : IDisposable
{
    private IntPtr _handle;

    private OcrEngineService(IntPtr handle) => _handle = handle;

    public static OcrEngineService CreateOnnx(string detModelPath, string recModelPath, int threads = 0)
    {
        var handle = NativeMethods.ocrpro_engine_create_onnx(detModelPath, recModelPath, threads);
        if (handle == IntPtr.Zero)
        {
            throw new InvalidOperationException("ONNX OCR 引擎初始化失败: " + NativeMethods.LastError);
        }
        return new OcrEngineService(handle);
    }

    public OcrDocumentService ProcessImages(IReadOnlyList<string> imagePaths, string title)
    {
        if (_handle == IntPtr.Zero) throw new ObjectDisposedException(nameof(OcrEngineService));
        if (imagePaths.Count == 0) throw new ArgumentException("至少需要一张图片", nameof(imagePaths));
        var pointers = new List<IntPtr>();
        var array = IntPtr.Zero;
        try
        {
            array = Marshal.AllocHGlobal(IntPtr.Size * imagePaths.Count);
            for (int i = 0; i < imagePaths.Count; i++)
            {
                var p = Marshal.StringToCoTaskMemUTF8(imagePaths[i]);
                pointers.Add(p);
                Marshal.WriteIntPtr(array, i * IntPtr.Size, p);
            }
            var doc = NativeMethods.ocrpro_engine_process_images(_handle, array, imagePaths.Count, title);
            if (doc == IntPtr.Zero)
            {
                throw new InvalidOperationException("OCR 识别失败: " + NativeMethods.LastError);
            }
            return OcrDocumentService.FromNativeHandle(doc);
        }
        finally
        {
            foreach (var p in pointers) Marshal.FreeCoTaskMem(p);
            if (array != IntPtr.Zero) Marshal.FreeHGlobal(array);
        }
    }

    public void Dispose()
    {
        if (_handle != IntPtr.Zero)
        {
            NativeMethods.ocrpro_engine_destroy(_handle);
            _handle = IntPtr.Zero;
        }
    }
}
