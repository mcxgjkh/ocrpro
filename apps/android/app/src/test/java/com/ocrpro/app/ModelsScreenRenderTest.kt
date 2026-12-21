package com.ocrpro.app

import android.graphics.Bitmap
import android.graphics.Canvas
import androidx.activity.ComponentActivity
import androidx.compose.ui.test.junit4.createAndroidComposeRule
import androidx.compose.ui.test.hasScrollAction
import androidx.compose.ui.test.onNodeWithText
import androidx.compose.ui.test.performScrollTo
import androidx.compose.ui.test.performScrollToIndex
import com.ocrpro.app.data.AppPreferences
import com.ocrpro.app.ui.screens.ModelsScreen
import com.ocrpro.app.ui.theme.OcrProTheme
import org.junit.Rule
import org.junit.Test
import org.junit.runner.RunWith
import org.robolectric.RobolectricTestRunner
import org.robolectric.annotation.Config
import org.robolectric.annotation.GraphicsMode
import java.io.File
import java.io.FileOutputStream

/**
 * Stage 7: JVM-rendered Compose integration tests (Robolectric native graphics).
 * Verifies the self-trained handwriting models reach the model page and captures
 * PNGs when -Docrpro.screenshotDir=<dir> is passed. Not a substitute for a real device.
 */
@RunWith(RobolectricTestRunner::class)
@GraphicsMode(GraphicsMode.Mode.NATIVE)
@Config(sdk = [34], qualifiers = "w411dp-h1600dp-xhdpi")
class ModelsScreenRenderTest {
    @get:Rule
    val rule = createAndroidComposeRule<ComponentActivity>()

    @Test
    fun modelPageShowsSelfTrainedHandwritingSection() {
        rule.setContent {
            OcrProTheme(themeMode = AppPreferences.THEME_DARK) { ModelsScreen() }
        }
        rule.waitForIdle()
        rule.onNodeWithText("模型").assertExists()
        rule.onNodeWithText("手写识别（自研，仅识别）").assertExists()
        rule.onNodeWithText("自研中文手写 SVTR-Lite 0.2.1").performScrollTo()
        rule.onNodeWithText("自研英文手写 SVTR-Lite 0.1.0").performScrollTo()
        saveScreenshot("models_dark")
    }

    @Test
    @Config(sdk = [34], qualifiers = "w360dp-h800dp-xhdpi")
    fun modelPageLightThemePhoneSize() {
        rule.setContent {
            OcrProTheme(themeMode = AppPreferences.THEME_LIGHT) { ModelsScreen() }
        }
        rule.waitForIdle()
        rule.onNodeWithText("模型").assertExists()
        rule.onNode(hasScrollAction()).performScrollToIndex(8)
        rule.waitForIdle()
        rule.onNodeWithText("自研中文手写 SVTR-Lite 0.2.1").assertExists()
        saveScreenshot("models_light_360x800")
    }

    private fun saveScreenshot(name: String) {
        val dir = System.getProperty("ocrpro.screenshotDir") ?: return
        rule.waitForIdle()
        val view = rule.activity.window.decorView
        if (view.width <= 0 || view.height <= 0) return
        val bitmap = Bitmap.createBitmap(view.width, view.height, Bitmap.Config.ARGB_8888)
        val canvas = Canvas(bitmap)
        rule.runOnUiThread { view.draw(canvas) }
        val outDir = File(dir).apply { mkdirs() }
        FileOutputStream(File(outDir, "$name.png")).use { out ->
            bitmap.compress(Bitmap.CompressFormat.PNG, 100, out)
        }
    }
}
