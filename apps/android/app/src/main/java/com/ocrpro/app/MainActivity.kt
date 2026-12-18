package com.ocrpro.app

import android.os.Bundle
import androidx.activity.ComponentActivity
import androidx.activity.compose.setContent
import androidx.compose.runtime.Composable
import com.ocrpro.app.ui.OcrProApp
import com.ocrpro.app.ui.theme.OcrProTheme

class MainActivity : ComponentActivity() {
    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        setContent {
            OcrProTheme {
                OcrProApp()
            }
        }
    }
}
