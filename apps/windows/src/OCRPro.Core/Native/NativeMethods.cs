using System.Reflection;
using System.Runtime.InteropServices;

namespace OCRPro.Core.Native;

/// <summary>P/Invoke declarations for the shared C ABI library (ocrpro / libocrpro.so).</summary>
public static class NativeMethods
{
    private const string LibraryName = "ocrpro";

    static NativeMethods()
    {
        NativeLibrary.SetDllImportResolver(typeof(NativeMethods).Assembly, Resolve);
    }

    private static IntPtr Resolve(string name, Assembly assembly, DllImportSearchPath? searchPath)
    {
        if (name != LibraryName) return IntPtr.Zero;
        if (NativeLibrary.TryLoad(name, assembly, searchPath, out var handle)) return handle;
        foreach (var candidate in new[]
                 {
                     "libocrpro.so", "ocrpro.dll", "libocrpro.dylib",
                 })
        {
            if (NativeLibrary.TryLoad(candidate, assembly, searchPath, out handle)) return handle;
        }
        var envPath = Environment.GetEnvironmentVariable("OCRPRO_LIBRARY_PATH");
        if (!string.IsNullOrWhiteSpace(envPath) && NativeLibrary.TryLoad(envPath, out handle))
        {
            return handle;
        }
        return IntPtr.Zero;
    }

    [DllImport(LibraryName, CallingConvention = CallingConvention.Cdecl)]
    public static extern IntPtr ocrpro_version();

    [DllImport(LibraryName, CallingConvention = CallingConvention.Cdecl)]
    public static extern IntPtr ocrpro_last_error();

    [DllImport(LibraryName, CallingConvention = CallingConvention.Cdecl)]
    public static extern IntPtr ocrpro_document_create();

    [DllImport(LibraryName, CallingConvention = CallingConvention.Cdecl)]
    public static extern void ocrpro_document_destroy(IntPtr doc);

    [DllImport(LibraryName, CallingConvention = CallingConvention.Cdecl)]
    public static extern IntPtr ocrpro_document_from_json(
        [MarshalAs(UnmanagedType.LPUTF8Str)] string json);

    [DllImport(LibraryName, CallingConvention = CallingConvention.Cdecl)]
    public static extern IntPtr ocrpro_document_to_json(IntPtr doc, int indent);

    [DllImport(LibraryName, CallingConvention = CallingConvention.Cdecl)]
    public static extern void ocrpro_free(IntPtr ptr);

    [DllImport(LibraryName, CallingConvention = CallingConvention.Cdecl)]
    public static extern int ocrpro_document_apply_edit(
        IntPtr doc, int pageIndex, [MarshalAs(UnmanagedType.LPUTF8Str)] string nodeId,
        [MarshalAs(UnmanagedType.LPUTF8Str)] string newText);

    [DllImport(LibraryName, CallingConvention = CallingConvention.Cdecl)]
    public static extern int ocrpro_document_confirm(
        IntPtr doc, int pageIndex, [MarshalAs(UnmanagedType.LPUTF8Str)] string nodeId);

    [DllImport(LibraryName, CallingConvention = CallingConvention.Cdecl)]
    public static extern int ocrpro_document_undo(IntPtr doc);

    [DllImport(LibraryName, CallingConvention = CallingConvention.Cdecl)]
    public static extern int ocrpro_document_page_count(IntPtr doc);

    [DllImport(LibraryName, CallingConvention = CallingConvention.Cdecl)]
    public static extern int ocrpro_document_review_count(IntPtr doc);

    [DllImport(LibraryName, CallingConvention = CallingConvention.Cdecl)]
    public static extern int ocrpro_export_docx(
        IntPtr doc, [MarshalAs(UnmanagedType.LPUTF8Str)] string outputPath,
        int preserveLayout, int includeReviewHighlights);

    [DllImport(LibraryName, CallingConvention = CallingConvention.Cdecl)]
    public static extern int ocrpro_export_pdf(
        IntPtr doc, [MarshalAs(UnmanagedType.LPUTF8Str)] string outputPath, int fidelity,
        IntPtr pageImagePaths, int pageImageCount);

    [DllImport(LibraryName, CallingConvention = CallingConvention.Cdecl)]
    public static extern IntPtr ocrpro_engine_create_onnx(
        [MarshalAs(UnmanagedType.LPUTF8Str)] string detModelPath,
        [MarshalAs(UnmanagedType.LPUTF8Str)] string recModelPath, int intraOpThreads);

    [DllImport(LibraryName, CallingConvention = CallingConvention.Cdecl)]
    public static extern void ocrpro_engine_destroy(IntPtr engine);

    [DllImport(LibraryName, CallingConvention = CallingConvention.Cdecl)]
    public static extern IntPtr ocrpro_engine_process_images(
        IntPtr engine, IntPtr imagePaths, int imageCount,
        [MarshalAs(UnmanagedType.LPUTF8Str)] string title);

    [DllImport(LibraryName, CallingConvention = CallingConvention.Cdecl)]
    public static extern int ocrpro_document_redo(IntPtr doc);

    [DllImport(LibraryName, CallingConvention = CallingConvention.Cdecl)]
    public static extern int ocrpro_document_confirm_all_review(IntPtr doc);

    [DllImport(LibraryName, CallingConvention = CallingConvention.Cdecl)]
    public static extern IntPtr ocrpro_pdf_extract_text(
        [MarshalAs(UnmanagedType.LPUTF8Str)] string pdfPath);

    // Formula recognizer (RapidLaTeXOCR ONNX: image_resizer + encoder + decoder + tokenizer)
    [DllImport(LibraryName, CallingConvention = CallingConvention.Cdecl)]
    public static extern IntPtr ocrpro_formula_recognizer_create(
        [MarshalAs(UnmanagedType.LPUTF8Str)] string modelDir,
        [MarshalAs(UnmanagedType.LPUTF8Str)] string provider, int allowCpuFallback);

    [DllImport(LibraryName, CallingConvention = CallingConvention.Cdecl)]
    public static extern void ocrpro_formula_recognizer_destroy(IntPtr recognizer);

    [DllImport(LibraryName, CallingConvention = CallingConvention.Cdecl)]
    public static extern IntPtr ocrpro_formula_recognize_rgb(
        IntPtr recognizer, byte[] pixels, int width, int height, int channels,
        out double confidence);

    [DllImport(LibraryName, CallingConvention = CallingConvention.Cdecl)]
    public static extern int ocrpro_document_apply_formulas(
        IntPtr doc, IntPtr recognizer,
        [MarshalAs(UnmanagedType.LPUTF8Str)] string imageRoot,
        out int candidates, out int recognized, out int failed, out int noImage);

    public static string PtrToUtf8AndFree(IntPtr ptr)
    {
        if (ptr == IntPtr.Zero) return "";
        try
        {
            return Marshal.PtrToStringUTF8(ptr) ?? "";
        }
        finally
        {
            ocrpro_free(ptr);
        }
    }

    public static string PtrToUtf8(IntPtr ptr) => ptr == IntPtr.Zero ? "" : Marshal.PtrToStringUTF8(ptr) ?? "";

    // Returned pointers are static/thread-local strings owned by the library: never free them.
    public static string Version => PtrToUtf8(ocrpro_version());
    public static string LastError => PtrToUtf8(ocrpro_last_error());
}
