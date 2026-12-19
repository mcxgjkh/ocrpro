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
 * Downloads and installs a registered model package (RapidOCR wheel from PyPI),
 * verifying every extracted model file against the SHA-256 in the bundled registry.
 * Only runs when the user taps the download button; no notes are ever uploaded.
 */
object ModelInstaller {
    const val MODEL_ID = "rapidocr-ppocrv4-onnx"

    class InstallResult(val version: String, val installedCount: Int)

    fun targetDir(context: Context): File =
        File(File(context.filesDir, "OCRProData"), "Models/General/$MODEL_ID/1.4.4")

    fun isInstalled(context: Context): Boolean {
        val dir = targetDir(context)
        return listOf(
            "ch_PP-OCRv4_det_infer.onnx",
            "ch_PP-OCRv4_rec_infer.onnx",
            "ch_ppocr_mobile_v2.0_cls_infer.onnx"
        ).all { File(dir, it).exists() }
    }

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

    private fun loadRegistry(context: Context): JSONObject {
        val text = context.assets.open("model_registry.json").bufferedReader().use { it.readText() }
        val models = JSONObject(text).getJSONArray("models")
        for (i in 0 until models.length()) {
            val model = models.getJSONObject(i)
            if (model.optString("id") == MODEL_ID) return model
        }
        throw IllegalStateException("模型注册表缺少 $MODEL_ID")
    }

    private fun download(url: String, dest: File) {
        val connection = (URL(url).openConnection() as HttpURLConnection).apply {
            connectTimeout = 30000
            readTimeout = 120000
            instanceFollowRedirects = true
        }
        try {
            connection.connect()
            if (connection.responseCode !in 200..299) {
                throw IllegalStateException("模型下载失败 HTTP ${connection.responseCode}")
            }
            connection.inputStream.use { input ->
                FileOutputStream(dest).use { output -> input.copyTo(output) }
            }
        } finally {
            connection.disconnect()
        }
    }

    /** Blocking; call from a background thread. */
    fun installRapidOcr(context: Context): InstallResult {
        val model = loadRegistry(context)
        if (!model.optBoolean("license_checked", false)) {
            throw IllegalStateException("模型许可证未核查，拒绝安装")
        }
        val version = model.optString("version")
        val pypi = JSONObject(URL("https://pypi.org/pypi/rapidocr-onnxruntime/$version/json")
            .openStream().bufferedReader().use { it.readText() })
        val urls = pypi.getJSONArray("urls")
        var wheelUrl = ""
        val fileSpecs = model.getJSONArray("files")
        val specs = (0 until fileSpecs.length()).map { fileSpecs.getJSONObject(it) }
        for (i in 0 until urls.length()) {
            val u = urls.getJSONObject(i)
            if (u.optString("filename").endsWith(".whl")) {
                wheelUrl = u.optString("url")
                break
            }
        }
        if (wheelUrl.isEmpty()) throw IllegalStateException("PyPI 未找到 wheel")

        val wheel = File(context.cacheDir, "rapidocr-$version.whl")
        if (!wheel.exists() || wheel.length() == 0L) download(wheelUrl, wheel)
        val target = targetDir(context).apply { mkdirs() }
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
        return InstallResult(version, installed)
    }

    fun onMain(block: () -> Unit) = Handler(Looper.getMainLooper()).post(block)
}
