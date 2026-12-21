package com.ocrpro.app

import com.ocrpro.app.data.ModelInstaller
import org.junit.Assert.assertEquals
import org.junit.Assert.assertTrue
import org.junit.Assume.assumeTrue
import org.junit.Test
import org.junit.runner.RunWith
import org.robolectric.RobolectricTestRunner
import org.robolectric.RuntimeEnvironment
import org.robolectric.annotation.Config

/**
 * Stage 7 offline install path: CI bundles the self-trained weights into the APK; the
 * app must install them from assets after SHA-256 verification, with no network.
 * Skipped automatically when running tests on a build without bundled weights.
 */
@RunWith(RobolectricTestRunner::class)
@Config(sdk = [34])
class BundledModelInstallTest {
    @Test
    fun installsBundledSelfTrainedModelsWithVerification() {
        val context = RuntimeEnvironment.getApplication()
        for (id in listOf("stage4-hwdb2all-svtrlite", "stage5-iam-en-svtrlite")) {
            assumeTrue("bundled assets present for $id", ModelInstaller.bundledAvailable(context, id))
            val result = ModelInstaller.installBundled(context, id)
            assertEquals(2, result.installedCount)
            assertTrue(ModelInstaller.isInstalled(context, id))
        }
    }
}
