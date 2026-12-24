package com.ocrpro.app.ui.theme

import androidx.compose.foundation.isSystemInDarkTheme
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.Typography
import androidx.compose.material3.darkColorScheme
import androidx.compose.material3.lightColorScheme
import androidx.compose.runtime.Composable
import androidx.compose.runtime.CompositionLocalProvider
import androidx.compose.runtime.remember
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.platform.LocalDensity
import androidx.compose.ui.text.TextStyle
import androidx.compose.ui.text.font.Font
import androidx.compose.ui.text.font.FontFamily
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.unit.Density
import androidx.compose.ui.unit.sp
import com.ocrpro.app.R
import com.ocrpro.app.data.AppPreferences

/** Source Serif 4 Semibold — brand wordmark only (plan §3.3). OFL 1.1. */
val BrandSerif = FontFamily(
    Font(R.font.source_serif_4_semibold, weight = FontWeight.SemiBold),
)

private fun materialScheme(p: Stage6Palette) = if (p.isDark) {
    darkColorScheme(
        primary = p.accent,
        onPrimary = p.onAccent,
        primaryContainer = p.accentBg,
        onPrimaryContainer = p.accent,
        secondary = p.textSecondary,
        onSecondary = p.background,
        secondaryContainer = p.surface2,
        onSecondaryContainer = p.textPrimary,
        background = p.background,
        onBackground = p.textPrimary,
        surface = p.surface1,
        onSurface = p.textPrimary,
        surfaceVariant = p.surface2,
        onSurfaceVariant = p.textSecondary,
        outline = p.border,
        outlineVariant = p.border,
        error = p.error,
        onError = p.background,
        scrim = p.scrim,
    )
} else {
    lightColorScheme(
        primary = p.accent,
        onPrimary = p.onAccent,
        primaryContainer = p.accentBg,
        onPrimaryContainer = p.accent,
        secondary = p.textSecondary,
        onSecondary = p.background,
        secondaryContainer = p.surface2,
        onSecondaryContainer = p.textPrimary,
        background = p.background,
        onBackground = p.textPrimary,
        surface = p.surface1,
        onSurface = p.textPrimary,
        surfaceVariant = p.surface2,
        onSurfaceVariant = p.textSecondary,
        outline = p.border,
        outlineVariant = p.border,
        error = p.error,
        onError = p.onAccent,
        scrim = p.scrim,
    )
}

private fun stage6Typography(scale: Float): Typography {
    fun t(size: Int, weight: FontWeight = FontWeight.Normal, lineHeight: Float = size * 1.5f) = TextStyle(
        fontSize = (size * scale).sp,
        lineHeight = (lineHeight * scale).sp,
        fontWeight = weight,
    )
    return Typography(
        headlineLarge = t(Stage6FontSizes.pageTitle, FontWeight.Bold, 32f),
        headlineMedium = t(Stage6FontSizes.pageTitle, FontWeight.Bold, 32f),
        headlineSmall = t(Stage6FontSizes.sectionTitle, FontWeight.Bold, 24f),
        titleLarge = t(Stage6FontSizes.sectionTitle, FontWeight.Bold, 24f),
        titleMedium = t(Stage6FontSizes.cardTitle, FontWeight.SemiBold, 20f),
        titleSmall = t(Stage6FontSizes.body, FontWeight.Medium, 19f),
        bodyLarge = t(Stage6FontSizes.body, FontWeight.Normal, 21f),
        bodyMedium = t(Stage6FontSizes.bodyCompact, FontWeight.Normal, 19f),
        bodySmall = t(Stage6FontSizes.caption, FontWeight.Normal, 16f),
        labelLarge = t(Stage6FontSizes.body, FontWeight.SemiBold, 18f),
        labelMedium = t(Stage6FontSizes.caption, FontWeight.SemiBold, 16f),
        labelSmall = t(Stage6FontSizes.status, FontWeight.Medium, 14f),
    )
}

/**
 * Fieldnote root theme (docs/design/design-tokens.json): pine-green actions on warm paper, applied to both
 * Material components and the custom [LocalStage6Palette]. [themeMode] follows
 * [AppPreferences] ("system" | "dark" | "light"); [fontSizeKey] scales text on
 * top of the system font scale.
 */
@Composable
fun OcrProTheme(
    themeMode: String = AppPreferences.THEME_SYSTEM,
    fontSizeKey: String = AppPreferences.FONT_DEFAULT,
    content: @Composable () -> Unit,
) {
    val dark = when (themeMode) {
        AppPreferences.THEME_DARK -> true
        AppPreferences.THEME_LIGHT -> false
        else -> isSystemInDarkTheme()
    }
    val palette = if (dark) FieldnoteDark else FieldnoteLight
    val scale = Stage6FontSizes.multiplier(fontSizeKey)
    val density = LocalDensity.current
    val scaledDensity = remember(density, scale) {
        Density(density = density.density, fontScale = density.fontScale * scale)
    }
    CompositionLocalProvider(
        LocalStage6Palette provides palette,
        LocalDensity provides scaledDensity,
    ) {
        MaterialTheme(
            colorScheme = materialScheme(palette),
            typography = stage6Typography(scale),
            content = content,
        )
    }
}
