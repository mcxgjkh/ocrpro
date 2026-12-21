package com.ocrpro.app.data

import android.content.Context
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.setValue

/**
 * App-level presentation preferences (stage 6): theme mode and font scale.
 * Persisted in SharedPreferences only — never touches notes or uploads anything.
 */
class AppPreferences(context: Context) {
    private val prefs = context.applicationContext
        .getSharedPreferences("ocrpro_stage6_prefs", Context.MODE_PRIVATE)

    var themeMode by mutableStateOf(prefs.getString(KEY_THEME, THEME_SYSTEM) ?: THEME_SYSTEM)
        private set

    var fontSize by mutableStateOf(prefs.getString(KEY_FONT, FONT_DEFAULT) ?: FONT_DEFAULT)
        private set

    /** Preferred recognition model id ("auto" = lightest installed general model) — stage 7. */
    var recognitionModelId by mutableStateOf(prefs.getString(KEY_REC_MODEL, REC_AUTO) ?: REC_AUTO)
        private set

    fun updateThemeMode(mode: String) {
        val normalized = if (mode in listOf(THEME_SYSTEM, THEME_DARK, THEME_LIGHT)) mode else THEME_SYSTEM
        themeMode = normalized
        prefs.edit().putString(KEY_THEME, normalized).apply()
    }

    fun updateFontSize(size: String) {
        val normalized = if (size in listOf(FONT_SMALL, FONT_DEFAULT, FONT_LARGE)) size else FONT_DEFAULT
        fontSize = normalized
        prefs.edit().putString(KEY_FONT, normalized).apply()
    }

    fun updateRecognitionModelId(modelId: String) {
        val normalized = modelId.trim().ifEmpty { REC_AUTO }
        recognitionModelId = normalized
        prefs.edit().putString(KEY_REC_MODEL, normalized).apply()
    }

    companion object {
        const val KEY_REC_MODEL = "recognition_model_id"
        const val REC_AUTO = "auto"
        const val KEY_THEME = "theme_mode"
        const val KEY_FONT = "font_scale"
        const val THEME_SYSTEM = "system"
        const val THEME_DARK = "dark"
        const val THEME_LIGHT = "light"
        const val FONT_SMALL = "small"
        const val FONT_DEFAULT = "default"
        const val FONT_LARGE = "large"
    }
}
