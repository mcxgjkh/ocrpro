using OCRPro.Core.Native;

namespace OCRPro.Core.Services;

/// <summary>Managed wrapper around the native ODM document handle.</summary>
public sealed class OcrDocumentService : IDisposable
{
    private IntPtr _handle;

    private OcrDocumentService(IntPtr handle) => _handle = handle;

    public static OcrDocumentService Create()
    {
        var handle = NativeMethods.ocrpro_document_create();
        if (handle == IntPtr.Zero) throw new InvalidOperationException(NativeMethods.LastError);
        return new OcrDocumentService(handle);
    }

    /// <summary>Wrap an already-created native document handle (takes ownership).</summary>
    public static OcrDocumentService FromNativeHandle(IntPtr handle)
    {
        if (handle == IntPtr.Zero) throw new InvalidOperationException("native document handle is null");
        return new OcrDocumentService(handle);
    }

    public static OcrDocumentService FromJson(string json)
    {
        var handle = NativeMethods.ocrpro_document_from_json(json);
        if (handle == IntPtr.Zero)
        {
            throw new InvalidOperationException($"ODM 解析失败: {NativeMethods.LastError}");
        }
        return new OcrDocumentService(handle);
    }

    public string ToJson(int indent = 2)
    {
        EnsureNotDisposed();
        var ptr = NativeMethods.ocrpro_document_to_json(_handle, indent);
        if (ptr == IntPtr.Zero) throw new InvalidOperationException(NativeMethods.LastError);
        return NativeMethods.PtrToUtf8AndFree(ptr);
    }

    public bool ApplyEdit(int pageIndex, string nodeId, string newText)
    {
        EnsureNotDisposed();
        return NativeMethods.ocrpro_document_apply_edit(_handle, pageIndex, nodeId, newText) != 0;
    }

    public bool Confirm(int pageIndex, string nodeId)
    {
        EnsureNotDisposed();
        return NativeMethods.ocrpro_document_confirm(_handle, pageIndex, nodeId) != 0;
    }

    public bool Redo()
    {
        if (_handle == IntPtr.Zero) return false;
        return NativeMethods.ocrpro_document_redo(_handle) != 0;
    }

    /// <summary>Confirms every node flagged for review; returns how many were confirmed.</summary>
    public int ConfirmAllReview()
    {
        if (_handle == IntPtr.Zero) return 0;
        return NativeMethods.ocrpro_document_confirm_all_review(_handle);
    }

    public bool Undo()
    {
        EnsureNotDisposed();
        return NativeMethods.ocrpro_document_undo(_handle) != 0;
    }

    public int PageCount => _handle == IntPtr.Zero ? 0 : NativeMethods.ocrpro_document_page_count(_handle);
    public int ReviewCount => _handle == IntPtr.Zero ? 0 : NativeMethods.ocrpro_document_review_count(_handle);

    public void ExportDocx(string path, bool preserveLayout = false, bool includeReviewHighlights = false)
    {
        EnsureNotDisposed();
        if (NativeMethods.ocrpro_export_docx(_handle, path, preserveLayout ? 1 : 0,
                includeReviewHighlights ? 1 : 0) == 0)
        {
            throw new InvalidOperationException($"DOCX 导出失败: {NativeMethods.LastError}");
        }
    }

    /// <summary>
    /// Fills Formula blocks that have no LaTeX yet (cropping each block from the page's
    /// original_image, resolved relative to <paramref name="imageRoot"/> when non-empty).
    /// Failed recognitions are marked unrecognized; a formula is never fabricated.
    /// </summary>
    public FormulaApplyCounts ApplyFormulas(FormulaRecognizerService recognizer, string imageRoot = "")
    {
        EnsureNotDisposed();
        if (recognizer is null) throw new ArgumentNullException(nameof(recognizer));
        var ok = NativeMethods.ocrpro_document_apply_formulas(
            _handle, recognizer.Handle, imageRoot,
            out var candidates, out var recognized, out var failed, out var noImage);
        if (ok == 0)
        {
            throw new InvalidOperationException($"公式回填失败: {NativeMethods.LastError}");
        }
        return new FormulaApplyCounts(candidates, recognized, failed, noImage);
    }

    public void ExportPdf(string path, IEnumerable<string>? fidelityPageImages = null)
    {
        EnsureNotDisposed();
        var images = fidelityPageImages?.ToArray() ?? Array.Empty<string>();
        var allocated = new List<IntPtr>();
        IntPtr arrayPtr = IntPtr.Zero;
        try
        {
            if (images.Length > 0)
            {
                arrayPtr = System.Runtime.InteropServices.Marshal.AllocHGlobal(IntPtr.Size * images.Length);
                for (int i = 0; i < images.Length; i++)
                {
                    var utf8 = System.Runtime.InteropServices.Marshal.StringToCoTaskMemUTF8(images[i]);
                    allocated.Add(utf8);
                    System.Runtime.InteropServices.Marshal.WriteIntPtr(arrayPtr, i * IntPtr.Size, utf8);
                }
            }
            var fidelity = images.Length > 0 ? 1 : 0;
            if (NativeMethods.ocrpro_export_pdf(_handle, path, fidelity, arrayPtr, images.Length) == 0)
            {
                throw new InvalidOperationException($"PDF 导出失败: {NativeMethods.LastError}");
            }
        }
        finally
        {
            foreach (var p in allocated) System.Runtime.InteropServices.Marshal.FreeCoTaskMem(p);
            if (arrayPtr != IntPtr.Zero) System.Runtime.InteropServices.Marshal.FreeHGlobal(arrayPtr);
        }
    }

    private void EnsureNotDisposed()
    {
        if (_handle == IntPtr.Zero) throw new ObjectDisposedException(nameof(OcrDocumentService));
    }

    public void Dispose()
    {
        if (_handle != IntPtr.Zero)
        {
            NativeMethods.ocrpro_document_destroy(_handle);
            _handle = IntPtr.Zero;
        }
    }
}
