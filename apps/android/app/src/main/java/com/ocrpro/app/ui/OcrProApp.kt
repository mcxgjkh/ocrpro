package com.ocrpro.app.ui

import android.net.Uri
import androidx.activity.compose.BackHandler
import androidx.compose.foundation.background
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.WindowInsets
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.safeDrawing
import androidx.compose.material.icons.Icons
import androidx.compose.material.icons.outlined.Description
import androidx.compose.material.icons.outlined.Inventory2
import androidx.compose.material.icons.outlined.Settings
import androidx.compose.material3.Scaffold
import androidx.compose.runtime.Composable
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.collectAsState
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateListOf
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.ui.Modifier
import androidx.compose.ui.platform.LocalContext
import androidx.work.WorkInfo
import androidx.work.WorkManager
import com.ocrpro.app.data.AppPreferences
import com.ocrpro.app.data.DocumentStore
import com.ocrpro.app.data.RecognitionWorker
import com.ocrpro.app.ui.screens.AllDocumentsScreen
import com.ocrpro.app.ui.screens.EditorScreen
import com.ocrpro.app.ui.screens.HomeScreen
import com.ocrpro.app.ui.screens.ImportImagesScreen
import com.ocrpro.app.ui.screens.ImportPdfScreen
import com.ocrpro.app.ui.screens.ModelsScreen
import com.ocrpro.app.ui.screens.RecognitionTaskScreen
import com.ocrpro.app.ui.screens.SearchScreen
import com.ocrpro.app.ui.screens.SettingsScreen
import com.ocrpro.app.ui.theme.LocalStage6Palette
import com.ocrpro.app.ui.theme.Stage6BottomBar

/** Complete navigation graph (plan §4.1). Every push goes through one stack + BackHandler. */
sealed interface Stage6Screen {
    data object Home : Stage6Screen
    data object AllDocuments : Stage6Screen
    data object Search : Stage6Screen
    data object Models : Stage6Screen
    data object Settings : Stage6Screen
    data class ImportImages(val files: List<String>) : Stage6Screen
    data class ImportPdf(val uri: Uri) : Stage6Screen
    data class RecognitionTask(val title: String, val pageCount: Int) : Stage6Screen
    data class Editor(
        val file: String,
        val initialPage: Int = 0,
        val openExportOnStart: Boolean = false,
    ) : Stage6Screen
}

private val TOP_LEVEL: Set<Stage6Screen> = setOf(
    Stage6Screen.Home, Stage6Screen.Models, Stage6Screen.Settings,
)

@Composable
fun OcrProApp(preferences: AppPreferences) {
    val context = LocalContext.current
    val palette = LocalStage6Palette.current
    val store = remember { DocumentStore(context) }
    val stack = remember { mutableStateListOf<Stage6Screen>(Stage6Screen.Home) }
    val current = stack.last()

    fun push(screen: Stage6Screen) {
        stack.add(screen)
    }

    fun pop() {
        if (stack.size > 1) stack.removeAt(stack.lastIndex)
    }

    fun switchTab(tab: Stage6Screen) {
        stack.clear()
        stack.add(tab)
    }

    // System back follows the same priority chain as the on-screen back button.
    BackHandler(enabled = stack.size > 1) { pop() }

    // Background recognition task observer: opening the editor happens once per success.
    val workManager = remember { WorkManager.getInstance(context) }
    val workInfos by workManager
        .getWorkInfosForUniqueWorkFlow(RecognitionWorker.WORK_NAME)
        .collectAsState(initial = emptyList())
    val activeInfo = workInfos.lastOrNull()
    var openedTaskId by remember { mutableStateOf<String?>(null) }

    LaunchedEffect(activeInfo?.id, activeInfo?.state) {
        val info = activeInfo ?: return@LaunchedEffect
        if (info.state == WorkInfo.State.SUCCEEDED) {
            val path = info.outputData.getString(RecognitionWorker.KEY_DOC_PATH)
            if (!path.isNullOrEmpty() && info.id.toString() != openedTaskId) {
                openedTaskId = info.id.toString()
                val last = stack.lastOrNull()
                // Drop the task/import screens that led to this document, keep stack healthy.
                if (last is Stage6Screen.RecognitionTask) {
                    pop()
                }
                if (stack.lastOrNull() !is Stage6Screen.Editor) {
                    push(Stage6Screen.Editor(path))
                }
            }
        }
    }

    Scaffold(
        containerColor = palette.background,
        contentWindowInsets = WindowInsets.safeDrawing,
        bottomBar = {
            if (current in TOP_LEVEL) {
                val selected = when (current) {
                    Stage6Screen.Home -> 0
                    Stage6Screen.Models -> 1
                    else -> 2
                }
                Stage6BottomBar(
                    items = listOf(
                        Triple("文档", Icons.Outlined.Description, selected == 0),
                        Triple("模型", Icons.Outlined.Inventory2, selected == 1),
                        Triple("设置", Icons.Outlined.Settings, selected == 2),
                    ),
                    onSelect = { index ->
                        if (index != selected) {
                            switchTab(
                                when (index) {
                                    0 -> Stage6Screen.Home
                                    1 -> Stage6Screen.Models
                                    else -> Stage6Screen.Settings
                                }
                            )
                        }
                    },
                )
            }
        },
    ) { inner ->
        Column(
            Modifier
                .padding(inner)
                .fillMaxSize()
                .background(palette.background)
        ) {
            when (val screen = current) {
                Stage6Screen.Home -> HomeScreen(
                    store = store,
                    onOpenDocument = { path, page -> push(Stage6Screen.Editor(path, page)) },
                    onOpenAllDocuments = { push(Stage6Screen.AllDocuments) },
                    onOpenSearch = { push(Stage6Screen.Search) },
                    onOpenSettings = { switchTab(Stage6Screen.Settings) },
                    onImagesPicked = { files -> push(Stage6Screen.ImportImages(files)) },
                    onPdfPicked = { uri -> push(Stage6Screen.ImportPdf(uri)) },
                    onStartTask = { title, count -> push(Stage6Screen.RecognitionTask(title, count)) },
                )

                Stage6Screen.AllDocuments -> AllDocumentsScreen(
                    onBack = { pop() },
                    onOpenDocument = { path, page -> push(Stage6Screen.Editor(path, page)) },
                )

                Stage6Screen.Search -> SearchScreen(
                    onBack = { pop() },
                    onOpenHit = { path, page -> push(Stage6Screen.Editor(path, page)) },
                )

                Stage6Screen.Models -> ModelsScreen()

                Stage6Screen.Settings -> SettingsScreen(
                    store = store,
                    preferences = preferences,
                    onOpenModels = { switchTab(Stage6Screen.Models) },
                )

                is Stage6Screen.ImportImages -> ImportImagesScreen(
                    files = screen.files,
                    onBack = { pop() },
                    onStart = { title ->
                        push(Stage6Screen.RecognitionTask(title, screen.files.size))
                    },
                )

                is Stage6Screen.ImportPdf -> ImportPdfScreen(
                    uri = screen.uri,
                    onBack = { pop() },
                    onTextLayerReady = { file ->
                        stack.removeAt(stack.lastIndex)
                        push(Stage6Screen.Editor(file))
                    },
                    onScannedPages = { title, count ->
                        stack.removeAt(stack.lastIndex)
                        push(Stage6Screen.RecognitionTask(title, count))
                    },
                )

                is Stage6Screen.RecognitionTask -> RecognitionTaskScreen(
                    title = screen.title,
                    pageCount = screen.pageCount,
                    onBack = { pop() }, // leaving the page does NOT cancel the task
                )

                is Stage6Screen.Editor -> EditorScreen(
                    store = store,
                    filePath = screen.file,
                    initialPage = screen.initialPage,
                    openExportOnStart = screen.openExportOnStart,
                    onBack = { pop() },
                )
            }
        }
    }
}
