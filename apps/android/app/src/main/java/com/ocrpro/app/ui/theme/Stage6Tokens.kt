package com.ocrpro.app.ui.theme

import androidx.compose.runtime.staticCompositionLocalOf
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp

/**
 * Stage-6 design tokens — "Graphite Editorial" (plan §3).
 * Dark is the primary theme; light uses the same component hierarchy and tokens.
 */
data class Stage6Palette(
    val isDark: Boolean,
    val background: Color,      // 全局背景
    val surface1: Color,        // 一级内容背景
    val surface2: Color,        // 二级内容背景
    val overlay: Color,         // 浮层背景
    val border: Color,          // 细边框
    val textPrimary: Color,     // 主文字
    val textSecondary: Color,   // 次级文字
    val textMuted: Color,       // 弱化文字
    val accent: Color,          // 主强调色（低饱和暖铜）
    val accentBg: Color,        // 强调色背景
    val onAccent: Color,        // 主按钮上的深色文字
    val success: Color,
    val warning: Color,
    val error: Color,
    val reviewBg: Color,        // 低置信度黄色提示背景
    val reviewText: Color,
    val scrim: Color,           // 底部面板/对话框遮罩
)

val GraphiteDark = Stage6Palette(
    isDark = true,
    background = Color(0xFF0B0D0B),
    surface1 = Color(0xFF141714),
    surface2 = Color(0xFF1C201C),
    overlay = Color(0xFF252925),
    border = Color(0xFF303630),
    textPrimary = Color(0xFFF1F1EB),
    textSecondary = Color(0xFFADB3AA),
    textMuted = Color(0xFF7D857C),
    accent = Color(0xFFBD7D5D),
    accentBg = Color(0xFF30231D),
    onAccent = Color(0xFF16110E),
    success = Color(0xFF8DB59A),
    warning = Color(0xFFE4C878),
    error = Color(0xFFDB8D83),
    reviewBg = Color(0xFF3A3220),
    reviewText = Color(0xFFE4C878),
    scrim = Color(0x99000000),
)

val GraphiteLight = Stage6Palette(
    isDark = false,
    background = Color(0xFFF3F2ED),
    surface1 = Color(0xFFFFFEFA),
    surface2 = Color(0xFFEBEAE3),
    overlay = Color(0xFFFFFFFF),
    border = Color(0xFFDCDCD3),
    textPrimary = Color(0xFF272B26),
    textSecondary = Color(0xFF646C63),
    textMuted = Color(0xFF8A9088),
    accent = Color(0xFF98634B),
    accentBg = Color(0xFFF0E3DB),
    onAccent = Color(0xFFFFFEFA),
    success = Color(0xFF3F7A55),
    warning = Color(0xFF8A6D1F),
    error = Color(0xFFB4534A),
    reviewBg = Color(0xFFFBF0C4),
    reviewText = Color(0xFF6B5410),
    scrim = Color(0x66000000),
)

val LocalStage6Palette = staticCompositionLocalOf { GraphiteDark }

/** Spacing scale (4dp base, plan §3.6). */
object Stage6Space {
    val x1 = 4.dp
    val x2 = 8.dp
    val x3 = 12.dp
    val x4 = 16.dp
    val x5 = 20.dp
    val x6 = 24.dp
    val x8 = 32.dp
    val pageHorizontal = 20.dp
    val sectionGap = 24.dp
    val cardPadding = 16.dp
    val iconText = 12.dp
    val minTouch = 48.dp
}

/** Font scale steps for the settings screen (multiplied with system font scale). */
object Stage6FontSizes {
    const val pageTitle = 26
    const val sectionTitle = 19
    const val cardTitle = 17
    const val body = 16
    const val bodyCompact = 15
    const val caption = 13
    const val status = 12
    const val pageNumberLarge = 22
    const val brand = 27

    fun multiplier(fontSizeKey: String): Float = when (fontSizeKey) {
        "small" -> 0.9f
        "large" -> 1.15f
        else -> 1.0f
    }
}

fun stage6Sp(size: Int): androidx.compose.ui.unit.TextUnit = size.sp
