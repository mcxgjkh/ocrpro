package com.ocrpro.app.data

import android.content.Context
import android.os.Handler
import android.os.Looper
import org.json.JSONObject
import java.io.File
import java.io.FileOutputStream
import java.net.HttpURLConnection
import java.net.URL
import java.security.MessageDigest
import java.security.NoSuchAlgorithmException
import java.util.zip.ZipInputStream

/**
 * Downloads and installs registered model packages, verifying every model file against
 * the SHA-256 in the bundled registry. Supports direct-URL packages (PP-OCRv5/v6 with
 * HTTP Range resume) and the legacy RapidOCR PyPI wheel (PP-OCRv4).
 * Only runs when the user taps a download button; notes are never uploaded.
 */
object ModelInstaller {
    data class ModelOption(
        val id: String,
        val title: String,
        val subtitle: String,
        val recommended: Boolean = false,
        /** Model tier shown to the user (plan 7.1). */
        val tier: String = "Standard",
        /** Registry category: General (det+rec) or *Handwriting (rec only, stage 7). */
        val category: String = "General",
    )

    class InstallResult(val modelId: String, val version: String, val installedCount: Int)

    val options = listOf(
        ModelOption(
            "ppocrv6-tiny-onnx",
            "PP-OCRv6 tiny（推荐）",
            "检测+识别 ONNX · 约 6 MB · 移动端最快，Apache-2.0",
            recommended = true,
            tier = "Lite",
        ),
        ModelOption(
            "ppocrv6-small-onnx",
            "PP-OCRv6 small",
            "检测+识别 ONNX · 约 30 MB · 真实样本 CER 最低，Apache-2.0",
            tier = "Standard",
        ),
        ModelOption(
            "ppocrv5-mobile-onnx",
            "PP-OCRv5 mobile",
            "检测+识别 ONNX · 约 20 MB · 均衡，Apache-2.0",
            tier = "Standard",
        ),
        ModelOption(
            "rapidocr-ppocrv4-onnx",
            "RapidOCR PP-OCRv4",
            "检测+识别+方向分类 ONNX · 约 15 MB · 旧基线，Apache-2.0",
            tier = "Standard",
        ),
        ModelOption(
            "stage4-hwdb2all-svtrlite",
            "自研中文手写 SVTR-Lite 0.2.1",
            "识别模型 · 约 14 MB · HWDB2.x test CER 0.2928 · 需搭配已安装的通用检测模型",
            tier = "Handwriting",
            category = "ChineseHandwriting",
        ),
        ModelOption(
            "stage5-iam-en-svtrlite",
            "自研英文手写 SVTR-Lite 0.1.0",
            "识别模型 · 约 14 MB · IAM test CER 0.374 · 需搭配已安装的通用检测模型",
            tier = "Handwriting",
            category = "EnglishHandwriting",
        ),
    )

    /** Registry categories of rec-only self-trained models paired with a general detector. */
    val handwritingCategories = setOf("ChineseHandwriting", "EnglishHandwriting")

    fun isHandwriting(modelId: String): Boolean =
        options.firstOrNull { it.id == modelId }?.category in handwritingCategories

    private fun loadRegistry(context: Context): JSONObject {
        val text = context.assets.open("model_registry.json").bufferedReader().use { it.readText() }
        return JSONObject(text)
    }

    private fun findModel(context: Context, modelId: String): JSONObject {
        val models = loadRegistry(context).getJSONArray("models")
        for (i in 0 until models.length()) {
            val model = models.getJSONObject(i)
            if (model.optString("id") == modelId) return model
        }
        throw IllegalStateException("模型注册表缺少 $modelId")
    }

    fun modelDir(context: Context, modelId: String): File {
        val model = findModel(context, modelId)
        val category = model.optString("category", "General")
        val version = model.optString("version")
        return File(File(context.filesDir, "OCRProData"), "Models/$category/$modelId/$version")
    }

    fun isInstalled(context: Context, modelId: String): Boolean {
        return runCatching {
            val model = findModel(context, modelId)
            val dir = modelDir(context, modelId)
            val files = model.getJSONArray("files")
            files.length() > 0 && (0 until files.length()).all { i ->
                val spec = files.getJSONObject(i)
                val f = File(dir, spec.getString("name"))
                f.isFile && f.length() == spec.optLong("size_bytes", f.length())
            }
        }.getOrDefault(false)
    }

    fun isInstalled(context: Context): Boolean =
        options.any { isInstalled(context, it.id) }

    private fun sha256(file: File): String {
        val digest = try {
            MessageDigest.getInstance("SHA-256")
        } catch (e: NoSuchAlgorithmException) {
            throw IllegalStateException("SHA-256 unavailable", e)
        }
        file.inputStream().use { input ->
            val buffer = ByteArray(256 * 1024)
            while (true) {
                val read = input.read(buffer)
                if (read <= 0) break
                digest.update(buffer, 0, read)
            }
        }
        return digest.digest().joinToString("") { "%02x".format(it) }
    }

    private fun openFollowing(url: String, existing: Long): Pair<HttpURLConnection, Int> {
        var current = URL(url)
        for (hop in 0 until 6) {
            val connection = (current.openConnection() as HttpURLConnection).apply {
                connectTimeout = 30000
                readTimeout = 60000
                instanceFollowRedirects = false
                setRequestProperty("User-Agent", "OCRPro/0.7 (Android)")
                setRequestProperty("Accept", "*/*")
                if (existing > 0) setRequestProperty("Range", "bytes=$existing-")
            }
            connection.connect()
            val code = connection.responseCode
            if (code in 300..399 && code != 304) {
                val location = connection.getHeaderField("Location")
                connection.disconnect()
                if (location.isNullOrBlank()) throw IllegalStateException("模型下载重定向缺少 Location（HTTP $code）")
                current = URL(current, location)
                continue
            }
            return connection to code
        }
        throw IllegalStateException("模型下载重定向次数过多")
    }

    /** Resumable download to [part] using HTTP Range; reports cumulative bytes via [onBytes]. */
    private fun downloadResumable(url: String, part: File, onBytes: ((Long) -> Unit)? = null) {
        val existing = if (part.exists()) part.length() else 0L
        val (connection, code) = openFollowing(url, existing)
        try {
            if (code !in 200..299) {
                val hint = when (code) {
                    403, 404 -> "（无法访问下载源；可改用离线安装或本机导入）"
                    else -> ""
                }
                throw IllegalStateException("模型下载失败 HTTP $code$hint")
            }
            val append = existing > 0 && code == 206
            var written = if (append) existing else 0L
            connection.inputStream.use { input ->
                FileOutputStream(part, append).use { output ->
                    val buffer = ByteArray(64 * 1024)
                    while (true) {
                        val read = input.read(buffer)
                        if (read <= 0) break
                        output.write(buffer, 0, read)
                        written += read
                        onBytes?.invoke(written)
                    }
                }
            }
        } finally {
            connection.disconnect()
        }
    }

    private fun installDirectUrls(
        context: Context,
        model: JSONObject,
        onProgress: ((Long, Long) -> Unit)? = null,
    ): InstallResult {
        val modelId = model.getString("id")
        val version = model.optString("version")
        val target = modelDir(context, modelId).apply { mkdirs() }
        val specs = model.getJSONArray("files")
        var installed = 0
        val totalBytes = (0 until specs.length()).sumOf { specs.getJSONObject(it).optLong("size_bytes", 0L) }
        var completedBefore = 0L
        for (i in 0 until specs.length()) {
            val spec = specs.getJSONObject(i)
            val name = spec.getString("name")
            val url = spec.optString("url")
            if (url.isNullOrEmpty()) throw IllegalStateException("模型缺少下载地址: $name")
            val part = File(target, "$name.part")
            val knownSize = spec.optLong("size_bytes", 0L)
            try {
                downloadResumable(url, part) { fileBytes ->
                    val total = if (totalBytes > 0) totalBytes else 0L
                    if (total > 0) onProgress?.invoke(completedBefore + fileBytes.coerceAtMost(knownSize), total)
                }
                completedBefore += if (knownSize > 0) knownSize else part.length()
                val actual = sha256(part)
                if (!actual.equals(spec.getString("sha256"), ignoreCase = true)) {
                    part.delete()
                    throw IllegalStateException("SHA-256 校验失败: $name")
                }
                val finalFile = File(target, name)
                if (finalFile.exists()) finalFile.delete()
                if (!part.renameTo(finalFile)) {
                    part.delete()
                    throw IllegalStateException("无法写入 $name")
                }
                installed++
            } catch (t: Throwable) {
                part.delete()
                throw t
            }
        }
        File(target.parentFile, "CURRENT").writeText("$version\n")
        return InstallResult(modelId, version, installed)
    }

    private fun installWheelModel(context: Context, model: JSONObject): InstallResult {
        val modelId = model.getString("id")
        val version = model.optString("version")
        val pypi = JSONObject(
            URL("https://pypi.org/pypi/rapidocr-onnxruntime/$version/json")
                .openStream().bufferedReader().use { it.readText() }
        )
        val urls = pypi.getJSONArray("urls")
        var wheelUrl = ""
        for (i in 0 until urls.length()) {
            val u = urls.getJSONObject(i)
            if (u.optString("filename").endsWith(".whl")) {
                wheelUrl = u.optString("url")
                break
            }
        }
        if (wheelUrl.isEmpty()) throw IllegalStateException("PyPI 未找到 wheel")

        val wheel = File(context.cacheDir, "rapidocr-$version.whl")
        if (!wheel.exists() || wheel.length() == 0L) downloadResumable(wheelUrl, wheel)
        val target = modelDir(context, modelId).apply { mkdirs() }
        val fileSpecs = model.getJSONArray("files")
        val specs = (0 until fileSpecs.length()).map { fileSpecs.getJSONObject(it) }
        var installed = 0
        try {
            ZipInputStream(wheel.inputStream().buffered()).use { zip ->
                while (true) {
                    val entry = zip.nextEntry ?: break
                    val spec = specs.firstOrNull { entry.name.endsWith("/" + it.getString("name")) }
                    if (spec == null) continue
                    val name = spec.getString("name")
                    val part = File(target, "$name.part")
                    FileOutputStream(part).use { out -> zip.copyTo(out) }
                    val actual = sha256(part)
                    if (!actual.equals(spec.getString("sha256"), ignoreCase = true)) {
                        part.delete()
                        throw IllegalStateException("SHA-256 校验失败: $name")
                    }
                    val finalFile = File(target, name)
                    if (finalFile.exists()) finalFile.delete()
                    if (!part.renameTo(finalFile)) {
                        part.delete()
                        throw IllegalStateException("无法写入 $name")
                    }
                    installed++
                }
            }
        } finally {
            wheel.delete()
        }
        if (installed != specs.size) {
            throw IllegalStateException("模型文件不完整：$installed/${specs.size}")
        }
        File(target.parentFile, "CURRENT").writeText("$version\n")
        return InstallResult(modelId, version, installed)
    }

    /** Blocking; call from a background thread. [onProgress] reports (bytesDone, bytesTotal). */
    fun install(
        context: Context,
        modelId: String,
        onProgress: ((Long, Long) -> Unit)? = null,
    ): InstallResult {
        val model = findModel(context, modelId)
        if (!model.optBoolean("license_checked", false)) {
            throw IllegalStateException("模型许可证未核查，拒绝安装")
        }
        val files = model.getJSONArray("files")
        val allUrls = files.length() > 0 && (0 until files.length()).all {
            !files.getJSONObject(it).optString("url").isNullOrEmpty()
        }
        return if (allUrls) installDirectUrls(context, model, onProgress) else installWheelModel(context, model)
    }

    fun installRapidOcr(context: Context): InstallResult = install(context, "rapidocr-ppocrv4-onnx")

    private fun bundledAssetNames(context: Context, modelId: String): List<String>? =
        runCatching { context.assets.list("bundled/$modelId")?.toList() }.getOrNull()

    /** True when the APK was built with this model's files under assets/bundled/<id>/. */
    fun bundledAvailable(context: Context, modelId: String): Boolean = runCatching {
        val model = findModel(context, modelId)
        val specs = model.getJSONArray("files")
        if (specs.length() == 0) return false
        val names = bundledAssetNames(context, modelId) ?: return false
        (0 until specs.length()).all { i -> names.contains(specs.getJSONObject(i).getString("name")) }
    }.getOrDefault(false)

    /**
     * Stage 7 offline install from the APK's bundled copy (assets/bundled/<id>/). Weight
     * files are verified with the same registry SHA-256 as online downloads and are
     * never added to the repository — only the CI-built APK carries them.
     */
    fun installBundled(context: Context, modelId: String): InstallResult {
        val model = findModel(context, modelId)
        if (!model.optBoolean("license_checked", false)) {
            throw IllegalStateException("模型许可证未核查，拒绝安装")
        }
        val version = model.optString("version")
        val target = modelDir(context, modelId).apply { mkdirs() }
        val specs = model.getJSONArray("files")
        var installed = 0
        for (i in 0 until specs.length()) {
            val spec = specs.getJSONObject(i)
            val name = spec.getString("name")
            val part = File(target, "$name.part")
            try {
                context.assets.open("bundled/$modelId/$name").use { input ->
                    FileOutputStream(part).use { out -> input.copyTo(out) }
                }
                val actual = sha256(part)
                if (!actual.equals(spec.getString("sha256"), ignoreCase = true)) {
                    part.delete()
                    throw IllegalStateException("SHA-256 校验失败: $name")
                }
                val finalFile = File(target, name)
                if (finalFile.exists()) finalFile.delete()
                if (!part.renameTo(finalFile)) {
                    part.delete()
                    throw IllegalStateException("无法写入 $name")
                }
                installed++
            } catch (t: Throwable) {
                part.delete()
                throw t
            }
        }
        File(target.parentFile, "CURRENT").writeText("$version\n")
        return InstallResult(modelId, version, installed)
    }

    /**
     * Stage 7: install a model from user-picked local files (SAF content URIs, e.g. the
     * weights copied to the phone's Download folder). Every file name must match the
     * registry entry and is verified against its SHA-256 before moving into place.
     * Keeps weights on-device; nothing is uploaded.
     */
    fun importLocal(context: Context, modelId: String, uris: List<android.net.Uri>): InstallResult {
        val model = findModel(context, modelId)
        if (!model.optBoolean("license_checked", false)) {
            throw IllegalStateException("模型许可证未核查，拒绝安装")
        }
        val version = model.optString("version")
        val target = modelDir(context, modelId).apply { mkdirs() }
        val fileSpecs = model.getJSONArray("files")
        val specs = (0 until fileSpecs.length()).map { fileSpecs.getJSONObject(it) }
        val resolver = context.contentResolver
        var installed = 0
        for (spec in specs) {
            val name = spec.getString("name")
            val uri = uris.firstOrNull { u ->
                runCatching { queryDisplayName(context, u) }.getOrNull() == name
            } ?: throw IllegalStateException("缺少模型文件：$name（请同时选择 ${specs.joinToString("、") { it.getString("name") }}）")
            val part = File(target, "$name.part")
            try {
                resolver.openInputStream(uri)?.use { input ->
                    FileOutputStream(part).use { out -> input.copyTo(out) }
                } ?: throw IllegalStateException("无法读取 $name")
                val actual = sha256(part)
                if (!actual.equals(spec.getString("sha256"), ignoreCase = true)) {
                    part.delete()
                    throw IllegalStateException("SHA-256 校验失败: $name")
                }
                val finalFile = File(target, name)
                if (finalFile.exists()) finalFile.delete()
                if (!part.renameTo(finalFile)) {
                    part.delete()
                    throw IllegalStateException("无法写入 $name")
                }
                installed++
            } catch (t: Throwable) {
                part.delete()
                throw t
            }
        }
        File(target.parentFile, "CURRENT").writeText("$version\n")
        return InstallResult(modelId, version, installed)
    }

    private fun queryDisplayName(context: Context, uri: android.net.Uri): String? {
        context.contentResolver.query(uri, arrayOf(android.provider.OpenableColumns.DISPLAY_NAME), null, null, null)?.use { c ->
            if (c.moveToFirst()) {
                val idx = c.getColumnIndex(android.provider.OpenableColumns.DISPLAY_NAME)
                if (idx >= 0) return c.getString(idx)
            }
        }
        return uri.lastPathSegment?.substringAfterLast('/')
    }

    fun onMain(block: () -> Unit) = Handler(Looper.getMainLooper()).post(block)
}
