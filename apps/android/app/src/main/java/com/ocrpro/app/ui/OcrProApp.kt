package com.ocrpro.app.ui

import androidx.compose.foundation.layout.padding
import androidx.compose.material.icons.Icons
import androidx.compose.material.icons.outlined.DocumentScanner
import androidx.compose.material.icons.outlined.Inventory2
import androidx.compose.material.icons.outlined.Settings
import androidx.compose.material3.Icon
import androidx.compose.material3.NavigationBar
import androidx.compose.material3.NavigationBarItem
import androidx.compose.material3.Scaffold
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.ui.Modifier
import androidx.compose.ui.platform.LocalContext
import com.ocrpro.app.data.DocumentStore
import com.ocrpro.app.ui.screens.EditorScreen
import com.ocrpro.app.ui.screens.HomeScreen
import com.ocrpro.app.ui.screens.ModelsScreen
import com.ocrpro.app.ui.screens.SettingsScreen
import java.io.File

private sealed interface Screen {
    data object Home : Screen
    data object Models : Screen
    data object Settings : Screen
    data class Editor(val file: File) : Screen
}

@Composable
fun OcrProApp() {
    val context = LocalContext.current
    val store = remember { DocumentStore(context) }
    var screen by remember { mutableStateOf<Screen>(Screen.Home) }

    Scaffold(
        bottomBar = {
            if (screen !is Screen.Editor) {
                NavigationBar {
                    NavigationBarItem(
                        selected = screen is Screen.Home,
                        onClick = { screen = Screen.Home },
                        icon = { Icon(Icons.Outlined.DocumentScanner, contentDescription = null) },
                        label = { Text("文档") },
                    )
                    NavigationBarItem(
                        selected = screen is Screen.Models,
                        onClick = { screen = Screen.Models },
                        icon = { Icon(Icons.Outlined.Inventory2, contentDescription = null) },
                        label = { Text("模型") },
                    )
                    NavigationBarItem(
                        selected = screen is Screen.Settings,
                        onClick = { screen = Screen.Settings },
                        icon = { Icon(Icons.Outlined.Settings, contentDescription = null) },
                        label = { Text("设置") },
                    )
                }
            }
        },
    ) { padding ->
        val modifier = Modifier.padding(padding)
        when (val current = screen) {
            is Screen.Home -> HomeScreen(
                store = store,
                modifier = modifier,
                onOpenDocument = { screen = Screen.Editor(it) },
            )
            is Screen.Models -> ModelsScreen(modifier)
            is Screen.Settings -> SettingsScreen(store, modifier)
            is Screen.Editor -> EditorScreen(
                store = store,
                file = current.file,
                onBack = { screen = Screen.Home },
            )
        }
    }
}
