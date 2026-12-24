package com.ocrpro.app.ui.theme

import androidx.compose.runtime.staticCompositionLocalOf
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp

/**
 * Fieldnote design tokens (docs/design/design-tokens.json) — calm paper surfaces,
 * pine-green actions. Field names keep the legacy Stage-6 naming for source
 * compatibility while values follow the Fieldnote system.
 */
data class Stage6Palette(
    val isDark: Boolean,
    val background: Color,      // 全局背景 bg
    val surface1: Color,        // 一级内容背景 surface
    val surface2: Color,        // 二级内容背景 / 输入框 surface2
    val surface3: Color,        // 三级内容背景 surface3
    val overlay: Color,         // 浮层 / 对话框 surface
    val border: Color,          // 细边框 line
    val textPrimary: Color,     // 主文字
    val textSecondary: Color,   // 次级文字
    val textMuted: Color,       // 弱化文字
    val accent: Color,          // 主强调色 pine green
    val accentStrong: Color,    // 深一档主色 / 深色主题强调文字
    val accentBg: Color,        // accentSoft
    val onAccent: Color,        // 主按钮上的文字
    val warm: Color,            // 暖橙：文档图标 / 次级强调
    val warmBg: Color,          // warmSoft
    val success: Color,
    val warning: Color,         // 警告文字（低置信度文字色）
    val error: Color,
    val errorBg: Color,
    val reviewBg: Color,        // 机器低置信度黄色背景（仅用于不确定性）
    val reviewText: Color,
    val scrim: Color,           // 底部面板/对话框遮罩
)

val FieldnoteLight = Stage6Palette(
    isDark = false,
    background = Color(0xFFF5F5F0),
    surface1 = Color(0xFFFFFFFF),
    surface2 = Color(0xFFECEEE8),
    surface3 = Color(0xFFE3E8E1),
    overlay = Color(0xFFFFFFFF),
    border = Color(0xFFDDE2DB),
    textPrimary = Color(0xFF202B26),
    textSecondary = Color(0xFF637069),
    textMuted = Color(0xFF89938C),
    accent = Color(0xFF2F6B57),
    accentStrong = Color(0xFF235543),
    accentBg = Color(0xFFE5F0EA),
    onAccent = Color(0xFFFFFFFF),
    warm = Color(0xFFB96E4D),
    warmBg = Color(0xFFF5EAE3),
    success = Color(0xFF2D7659),
    warning = Color(0xFF684E16),
    error = Color(0xFFB94D48),
    errorBg = Color(0xFFF8E9E6),
    reviewBg = Color(0xFFF7E6A7),
    reviewText = Color(0xFF684E16),
    scrim = Color(0x75110D0B),
)

val FieldnoteDark = Stage6Palette(
    isDark = true,
    background = Color(0xFF171D19),
    surface1 = Color(0xFF202923),
    surface2 = Color(0xFF28332C),
    surface3 = Color(0xFF334038),
    overlay = Color(0xFF202923),
    border = Color(0xFF39463E),
    textPrimary = Color(0xFFF0F2EC),
    textSecondary = Color(0xFFB4BFB6),
    textMuted = Color(0xFF87958B),
    accent = Color(0xFF92C7A9),
    accentStrong = Color(0xFFB5DEC4),
    accentBg = Color(0xFF2B4436),
    onAccent = Color(0xFF15231B),
    warm = Color(0xFFD69A7C),
    warmBg = Color(0xFF48362D),
    success = Color(0xFF9CD6B6),
    warning = Color(0xFFF6E5A4),
    error = Color(0xFFF09A91),
    errorBg = Color(0xFF482E2B),
    reviewBg = Color(0xFF5A4B24),
    reviewText = Color(0xFFF6E5A4),
    scrim = Color(0x9E000000),
)

/** Legacy aliases kept for existing imports. */
val GraphiteDark = FieldnoteDark
val GraphiteLight = FieldnoteLight

val LocalStage6Palette = staticCompositionLocalOf { FieldnoteDark }

/** Spacing scale from design-tokens.json: 4 / 8 / 12 / 16 / 24 / 32 / 40 / 48. */
object Stage6Space {
    val x1 = 4.dp
    val x2 = 8.dp
    val x3 = 12.dp
    val x4 = 16.dp
    val x5 = 20.dp
    val x6 = 24.dp
    val x8 = 32.dp
    val pageHorizontal = 18.dp
    val sectionGap = 22.dp
    val cardPadding = 15.dp
    val iconText = 12.dp
    val minTouch = 44.dp
}

/** Typography scale from design-tokens.json (multiplied with system font scale). */
object Stage6FontSizes {
    const val pageTitle = 25
    const val sectionTitle = 17
    const val cardTitle = 14
    const val body = 13
    const val bodyCompact = 12
    const val caption = 11
    const val status = 10
    const val pageNumberLarge = 20
    const val brand = 24

    fun multiplier(fontSizeKey: String): Float = when (fontSizeKey) {
        "small" -> 0.9f
        "large" -> 1.15f
        else -> 1.0f
    }
}

fun stage6Sp(size: Int): androidx.compose.ui.unit.TextUnit = size.sp
