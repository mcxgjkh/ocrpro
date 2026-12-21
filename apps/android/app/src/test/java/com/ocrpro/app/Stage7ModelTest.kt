package com.ocrpro.app

import com.ocrpro.app.data.ModelInstaller
import com.ocrpro.app.data.ModelSelection
import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertNull
import org.junit.Assert.assertTrue
import org.junit.Test
import java.io.File

class Stage7ModelTest {
    @Test
    fun preferHandwritingModelWhenDetectorIsInstalled() {
        val picked = ModelSelection.pick(
            preferredId = "stage4-hwdb2all-svtrlite",
            installedGeneralIds = listOf("ppocrv6-tiny-onnx"),
            installedHandwritingIds = listOf("stage4-hwdb2all-svtrlite"),
        )
        assertEquals("stage4-hwdb2all-svtrlite", picked)
    }

    @Test
    fun handwritingModelIsUnusableWithoutGeneralDetector() {
        val picked = ModelSelection.pick(
            preferredId = "stage4-hwdb2all-svtrlite",
            installedGeneralIds = emptyList(),
            installedHandwritingIds = listOf("stage4-hwdb2all-svtrlite"),
        )
        assertNull(picked)
    }

    @Test
    fun fallsBackToLightestGeneralModelWhenPreferenceMissing() {
        assertEquals(
            "ppocrv6-tiny-onnx",
            ModelSelection.pick(
                preferredId = "stage5-iam-en-svtrlite",
                installedGeneralIds = listOf("ppocrv6-tiny-onnx", "ppocrv6-small-onnx"),
                installedHandwritingIds = emptyList(),
            ),
        )
        assertEquals(
            "ppocrv6-tiny-onnx",
            ModelSelection.pick("auto", listOf("ppocrv6-tiny-onnx"), emptyList()),
        )
        assertEquals(
            "ppocrv6-small-onnx",
            ModelSelection.pick("ppocrv6-small-onnx", listOf("ppocrv6-tiny-onnx", "ppocrv6-small-onnx"), emptyList()),
        )
    }

    @Test
    fun modelOptionsExposeSelfTrainedHandwritingModels() {
        val ids = ModelInstaller.options.map { it.id }
        assertTrue(ids.contains("stage4-hwdb2all-svtrlite"))
        assertTrue(ids.contains("stage5-iam-en-svtrlite"))
        assertTrue(ModelInstaller.isHandwriting("stage4-hwdb2all-svtrlite"))
        assertTrue(ModelInstaller.isHandwriting("stage5-iam-en-svtrlite"))
        assertFalse(ModelInstaller.isHandwriting("ppocrv6-tiny-onnx"))
    }

    @Test
    fun registryEntriesForHandwritingModelsAreDownloadable() {
        val file = listOf(
            File("../../../ml/models/model_registry.json"),
            File("ml/models/model_registry.json"),
        ).firstOrNull { it.isFile } ?: return // unit test run outside the repo checkout
        val text = file.readText()
        for (id in listOf("stage4-hwdb2all-svtrlite", "stage5-iam-en-svtrlite")) {
            assertTrue("$id in registry", text.contains("\"id\": \"$id\""))
        }
        // Each self-trained model needs both the ONNX graph and its external data file
        // with release URLs; org.json is a stub in plain JVM unit tests, so check raw text.
        assertTrue(text.contains("\"name\": \"rec.onnx.data\""))
        assertTrue(text.contains("releases/download/personal-models-stage7/stage4-hwdb2all-svtrlite-0.2.1-rec.onnx"))
        assertTrue(text.contains("releases/download/personal-models-stage7/stage4-hwdb2all-svtrlite-0.2.1-rec.onnx.data"))
        assertTrue(text.contains("releases/download/personal-models-stage7/stage5-iam-en-svtrlite-0.1.0-rec.onnx"))
        assertTrue(text.contains("releases/download/personal-models-stage7/stage5-iam-en-svtrlite-0.1.0-rec.onnx.data"))
        assertTrue(text.contains("d86634cce0bc1b883a72312fcdce1dcd9682378132309e2f5371cd23bab12cff"))
        assertTrue(text.contains("55d35354f4a6c02847693a5ec9db0e692f33503d997aa542780e2325dcf1a328"))
        assertTrue(text.contains("f813a343c09c896222aa1245c2eb03296215ea432924764c4b0ba770d9d6b8fb"))
        assertTrue(text.contains("68edb17c5c059646f0c86663cc07583f7cd2a5dd6660a583e07df3ae9e46d7df"))
    }
}
