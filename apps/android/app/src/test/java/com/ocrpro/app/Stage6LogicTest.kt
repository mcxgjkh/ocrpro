package com.ocrpro.app

import com.ocrpro.app.ui.Stage6Logic
import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertNotEquals
import org.junit.Assert.assertNull
import org.junit.Assert.assertTrue
import org.junit.Test

class Stage6LogicTest {
    @Test
    fun pageKeyIsStableForSamePageAndDistinctAcrossPages() {
        val a = Stage6Logic.pageIdentityKey(0, "/data/pages/page-1.png")
        val b = Stage6Logic.pageIdentityKey(0, "/data/pages/page-1.png")
        val c = Stage6Logic.pageIdentityKey(1, "/data/pages/page-2.png")
        assertEquals(a, b)
        assertNotEquals(a, c)
        // Same index but a different original image must never collide.
        assertNotEquals(
            Stage6Logic.pageIdentityKey(0, "/data/a.png"),
            Stage6Logic.pageIdentityKey(0, "/data/b.png"),
        )
    }

    @Test
    fun exportFileNameGetsExtensionOnce() {
        assertEquals("笔记.docx", Stage6Logic.suggestedExportFileName("笔记", "docx"))
        assertEquals("笔记.docx", Stage6Logic.suggestedExportFileName("笔记.docx", "docx"))
        assertEquals("笔记.DOCX", Stage6Logic.suggestedExportFileName("笔记.DOCX", "docx"))
        assertEquals("OCR Pro.pdf", Stage6Logic.suggestedExportFileName("   ", "pdf"))
    }

    @Test
    fun hitTestPicksSmallestContainingBoxInPageSpace() {
        val nodes = listOf(
            "big" to floatArrayOf(0f, 0f, 100f, 100f),
            "small" to floatArrayOf(10f, 10f, 20f, 20f),
        )
        assertEquals("small", Stage6Logic.hitTest(nodes, 15f, 15f))
        assertEquals("big", Stage6Logic.hitTest(nodes, 90f, 90f))
        assertNull(Stage6Logic.hitTest(nodes, 200f, 200f))
    }

    @Test
    fun exportSheetCannotDismissWhileExporting() {
        assertFalse(Stage6Logic.canDismissExportSheet(exporting = true))
        assertTrue(Stage6Logic.canDismissExportSheet(exporting = false))
    }
}
