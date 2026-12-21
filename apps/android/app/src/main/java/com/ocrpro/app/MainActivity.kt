package com.ocrpro.app

import android.os.Bundle
import androidx.activity.ComponentActivity
import androidx.activity.compose.setContent
import androidx.activity.enableEdgeToEdge
import androidx.compose.runtime.remember
import com.ocrpro.app.data.AppPreferences
import com.ocrpro.app.data.CrashLog
import com.ocrpro.app.ui.OcrProApp
import com.ocrpro.app.ui.theme.OcrProTheme

class MainActivity : ComponentActivity() {
    override fun onCreate(savedInstanceState: Bundle?) {
        // Stage 7: local-only crash log (never uploaded), readable in Settings -> 关于.
        CrashLog.install(applicationContext)
        // Android 15+ enforces edge-to-edge; screens consume WindowInsets explicitly (plan §16.1).
        enableEdgeToEdge()
        super.onCreate(savedInstanceState)
        setContent {
            val preferences = remember { AppPreferences(this) }
            OcrProTheme(themeMode = preferences.themeMode, fontSizeKey = preferences.fontSize) {
                OcrProApp(preferences)
            }
        }
    }
}
