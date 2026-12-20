package com.ocrpro.app.ui

import android.graphics.Bitmap
import android.graphics.BitmapFactory
import android.util.LruCache
import androidx.compose.foundation.Image
import androidx.compose.foundation.background
import androidx.compose.foundation.layout.Box
import androidx.compose.runtime.Composable
import androidx.compose.runtime.getValue
import androidx.compose.runtime.produceState
import androidx.compose.ui.Modifier
import androidx.compose.ui.graphics.ImageBitmap
import androidx.compose.ui.graphics.asImageBitmap
import androidx.compose.ui.layout.ContentScale
import com.ocrpro.app.ui.theme.LocalStage6Palette
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.withContext
import java.io.File

/** Small LRU cache for page thumbnails; decoding happens off the main thread via [PageThumb]. */
private val thumbCache = object : LruCache<String, Bitmap>(24 * 1024 * 1024) {
    override fun sizeOf(key: String, value: Bitmap): Int = value.byteCount.coerceAtLeast(1)
}

fun clearThumbnailCache() = thumbCache.evictAll()

/** Decodes a downsampled bitmap sized for `reqW`x`reqH`; returns null when unavailable. */
fun loadThumbBitmap(path: String, reqW: Int, reqH: Int): Bitmap? {
    if (path.isBlank() || !File(path).isFile) return null
    val key = "$path@${reqW}x$reqH"
    thumbCache.get(key)?.let { return it }
    return runCatching {
        val bounds = BitmapFactory.Options().apply { inJustDecodeBounds = true }
        BitmapFactory.decodeFile(path, bounds)
        val w = bounds.outWidth
        val h = bounds.outHeight
        if (w <= 0 || h <= 0) return null
        var sample = 1
        while (w / (sample * 2) >= reqW && h / (sample * 2) >= reqH) sample *= 2
        val opts = BitmapFactory.Options().apply {
            inSampleSize = sample
            inPreferredConfig = Bitmap.Config.RGB_565
        }
        val bmp = BitmapFactory.decodeFile(path, opts) ?: return null
        thumbCache.put(key, bmp)
        bmp
    }.getOrNull()
}

/** Async page thumbnail; placeholder uses the palette surface when the image is missing. */
@Composable
fun PageThumb(
    path: String,
    modifier: Modifier = Modifier,
    reqW: Int = 160,
    reqH: Int = 220,
) {
    val palette = LocalStage6Palette.current
    val bitmap by produceState<ImageBitmap?>(initialValue = null, path, reqW, reqH) {
        value = withContext(Dispatchers.IO) { loadThumbBitmap(path, reqW, reqH)?.asImageBitmap() }
    }
    val current = bitmap
    if (current != null) {
        Image(
            bitmap = current,
            contentDescription = null,
            contentScale = ContentScale.Crop,
            modifier = modifier,
        )
    } else {
        Box(modifier.background(palette.surface2))
    }
}
