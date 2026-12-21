package com.ocrpro.app

import com.ocrpro.app.data.CrashLog
import org.junit.Assert.assertTrue
import org.junit.Test
import java.io.File
import java.nio.file.Files
import java.util.Date

class Stage7DiagnosticsTest {
    @Test
    fun crashRecordContainsStampThreadAndStack() {
        val err = IllegalStateException("boom")
        val text = CrashLog.format("main", err, Date(0))
        assertTrue(text.contains("[main]"))
        assertTrue(text.contains("IllegalStateException: boom"))
        assertTrue(text.contains("Stage7DiagnosticsTest"))
    }

    @Test
    fun appendLimitedKeepsNewestTailWithinCap() {
        val dir = Files.createTempDirectory("crashlog").toFile()
        try {
            val file = File(dir, "crash.log")
            CrashLog.appendLimited(file, "A".repeat(100), maxBytes = 150)
            CrashLog.appendLimited(file, "B".repeat(100), maxBytes = 150)
            val content = file.readText()
            assertTrue(content.length <= 150)
            assertTrue(content.endsWith("B".repeat(100)))
            assertTrue(content.contains("A"))
        } finally {
            dir.deleteRecursively()
        }
    }
}
