package com.ocrpro.app.ui.theme

import androidx.compose.foundation.BorderStroke
import androidx.compose.foundation.background
import androidx.compose.foundation.border
import androidx.compose.foundation.clickable
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.RowScope
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.defaultMinSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.layout.widthIn
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.foundation.text.BasicTextField
import androidx.compose.material.icons.Icons
import androidx.compose.material.icons.automirrored.outlined.ArrowBack
import androidx.compose.material.icons.outlined.Info
import androidx.compose.material3.DropdownMenu
import androidx.compose.material3.Icon
import androidx.compose.material3.LocalContentColor
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.Surface
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.runtime.CompositionLocalProvider
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.SolidColor
import androidx.compose.ui.graphics.vector.ImageVector
import androidx.compose.ui.text.TextStyle
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp

@Composable
fun Stage6PrimaryButton(
    text: String,
    onClick: () -> Unit,
    modifier: Modifier = Modifier,
    enabled: Boolean = true,
    leadingIcon: ImageVector? = null,
) {
    val palette = LocalStage6Palette.current
    val background = if (enabled) palette.accent else palette.surface2
    val contentColor = if (enabled) palette.onAccent else palette.textMuted
    Surface(
        onClick = onClick,
        enabled = enabled,
        modifier = modifier.defaultMinSize(minHeight = Stage6Space.minTouch),
        shape = Stage6Corners.button(),
        color = background,
        contentColor = contentColor,
    ) {
        Row(
            modifier = Modifier.padding(horizontal = Stage6Space.x5),
            verticalAlignment = Alignment.CenterVertically,
            horizontalArrangement = Arrangement.Center,
        ) {
            if (leadingIcon != null) {
                Icon(leadingIcon, contentDescription = null, modifier = Modifier.size(20.dp))
                Spacer(Modifier.width(Stage6Space.x2))
            }
            Text(text, style = MaterialTheme.typography.labelLarge, maxLines = 1, overflow = TextOverflow.Ellipsis)
        }
    }
}

@Composable
fun Stage6SecondaryButton(
    text: String,
    onClick: () -> Unit,
    modifier: Modifier = Modifier,
    enabled: Boolean = true,
    leadingIcon: ImageVector? = null,
) {
    val palette = LocalStage6Palette.current
    val contentColor = if (enabled) palette.textPrimary else palette.textMuted
    Surface(
        onClick = onClick,
        enabled = enabled,
        modifier = modifier.defaultMinSize(minHeight = Stage6Space.minTouch),
        shape = Stage6Corners.button(),
        color = palette.surface1,
        contentColor = contentColor,
        border = BorderStroke(1.dp, if (enabled) palette.border else palette.surface2),
    ) {
        Row(
            modifier = Modifier.padding(horizontal = Stage6Space.x4, vertical = 10.dp),
            verticalAlignment = Alignment.CenterVertically,
            horizontalArrangement = Arrangement.Center,
        ) {
            if (leadingIcon != null) {
                Icon(leadingIcon, contentDescription = null, modifier = Modifier.size(20.dp))
                Spacer(Modifier.width(Stage6Space.x2))
            }
            Text(text, style = MaterialTheme.typography.labelLarge, maxLines = 1, overflow = TextOverflow.Ellipsis)
        }
    }
}

/** 48dp touch target, ~22dp icon, no background (plan §14.1). */
@Composable
fun Stage6IconButton(
    icon: ImageVector,
    contentDescription: String?,
    onClick: () -> Unit,
    modifier: Modifier = Modifier,
    enabled: Boolean = true,
    tint: Color? = null,
) {
    val palette = LocalStage6Palette.current
    Box(
        modifier = modifier
            .size(Stage6Space.minTouch)
            .clickable(enabled = enabled, onClick = onClick),
        contentAlignment = Alignment.Center,
    ) {
        Icon(
            imageVector = icon,
            contentDescription = contentDescription,
            modifier = Modifier.size(22.dp),
            tint = when {
                !enabled -> palette.textMuted.copy(alpha = 0.45f)
                tint != null -> tint
                else -> palette.textSecondary
            },
        )
    }
}

/** Thin 1dp border card with the shared smooth corner path; no shadow. */
@Composable
fun Stage6Card(
    modifier: Modifier = Modifier,
    onClick: (() -> Unit)? = null,
    selected: Boolean = false,
    backgroundColor: Color? = null,
    contentPadding: Int = 16,
    content: @Composable () -> Unit,
) {
    val palette = LocalStage6Palette.current
    val shape = Stage6Corners.card()
    val color = backgroundColor ?: palette.surface1
    val border = BorderStroke(1.dp, if (selected) palette.accent else palette.border)
    if (onClick != null) {
        Surface(
            onClick = onClick,
            modifier = modifier,
            shape = shape,
            color = color,
            border = border,
        ) {
            Box(Modifier.padding(contentPadding.dp)) { content() }
        }
    } else {
        Surface(
            modifier = modifier,
            shape = shape,
            color = color,
            border = border,
            shadowElevation = 1.dp,
        ) {
            Box(Modifier.padding(contentPadding.dp)) { content() }
        }
    }
}

@Composable
fun Stage6SectionHeader(text: String, modifier: Modifier = Modifier, trailing: (@Composable RowScope.() -> Unit)? = null) {
    val palette = LocalStage6Palette.current
    Row(
        modifier = modifier.fillMaxWidth().padding(top = Stage6Space.x6, bottom = Stage6Space.x3),
        verticalAlignment = Alignment.CenterVertically,
    ) {
        Text(
            text = text,
            style = MaterialTheme.typography.titleLarge,
            color = palette.textPrimary,
            modifier = Modifier.weight(1f),
        )
        trailing?.invoke(this)
    }
}

@Composable
fun Stage6Divider(modifier: Modifier = Modifier, color: Color? = null) {
    val palette = LocalStage6Palette.current
    Box(modifier.fillMaxWidth().height(1.dp).background(color ?: palette.border))
}

/** Two/multi-option segmented control: thin border, accent-tinted selected segment. */
@Composable
fun Stage6Segmented(
    options: List<String>,
    selectedIndex: Int,
    onSelect: (Int) -> Unit,
    modifier: Modifier = Modifier,
) {
    val palette = LocalStage6Palette.current
    val shape = Stage6Corners.field()
    Surface(
        modifier = modifier,
        shape = shape,
        color = palette.surface2,
        border = BorderStroke(1.dp, palette.border),
    ) {
        Row(Modifier.padding(3.dp)) {
            options.forEachIndexed { index, label ->
                val selected = index == selectedIndex
                Surface(
                    onClick = { onSelect(index) },
                    shape = Stage6Corners.field(),
                    color = if (selected) palette.accentBg else Color.Transparent,
                    border = if (selected) BorderStroke(1.dp, palette.accent) else null,
                    modifier = Modifier.weight(1f).defaultMinSize(minHeight = 40.dp),
                ) {
                    Box(Modifier.padding(horizontal = Stage6Space.x3, vertical = Stage6Space.x2), contentAlignment = Alignment.Center) {
                        Text(
                            text = label,
                            style = MaterialTheme.typography.labelLarge,
                            color = if (selected) palette.accent else palette.textSecondary,
                            maxLines = 1,
                        )
                    }
                }
            }
        }
    }
}

/** Text field with stage-6 field shape, 1dp border, accent border when focused. */
@Composable
fun Stage6TextField(
    value: String,
    onValueChange: (String) -> Unit,
    modifier: Modifier = Modifier,
    placeholder: String = "",
    singleLine: Boolean = true,
    enabled: Boolean = true,
    textStyle: TextStyle = MaterialTheme.typography.bodyLarge,
    leadingIcon: ImageVector? = null,
) {
    val palette = LocalStage6Palette.current
    val shape = Stage6Corners.field()
    BasicTextField(
        value = value,
        onValueChange = onValueChange,
        enabled = enabled,
        singleLine = singleLine,
        textStyle = textStyle.copy(color = palette.textPrimary),
        cursorBrush = SolidColor(palette.accent),
        modifier = modifier,
        decorationBox = { inner ->
            Surface(
                shape = shape,
                color = palette.surface2,
                border = BorderStroke(1.dp, palette.border),
                modifier = Modifier.fillMaxWidth(),
            ) {
                Row(
                    modifier = Modifier.padding(horizontal = Stage6Space.x3, vertical = 10.dp),
                    verticalAlignment = Alignment.CenterVertically,
                ) {
                    if (leadingIcon != null) {
                        Icon(leadingIcon, contentDescription = null, tint = palette.textMuted, modifier = Modifier.size(18.dp))
                        Spacer(Modifier.width(Stage6Space.x2))
                    }
                    Box(Modifier.weight(1f)) {
                        if (value.isEmpty()) {
                            Text(placeholder, style = textStyle, color = palette.textMuted)
                        }
                        CompositionLocalProvider(LocalContentColor provides palette.textPrimary) {
                            inner()
                        }
                    }
                }
            }
        },
    )
}

@Composable
fun Stage6Tag(text: String, modifier: Modifier = Modifier, tint: Color? = null, background: Color? = null) {
    val palette = LocalStage6Palette.current
    Box(
        modifier = modifier
            .background(background ?: palette.surface2, Stage6Corners.tag())
            .border(1.dp, (tint ?: palette.textSecondary).copy(alpha = 0.14f), Stage6Corners.tag())
            .padding(horizontal = 10.dp, vertical = 4.dp),
    ) {
        Text(text, style = MaterialTheme.typography.labelSmall, color = tint ?: palette.textSecondary, maxLines = 1)
    }
}

/** Screen top bar: optional back icon, title (brand serif for home), trailing actions. */
@Composable
fun Stage6TopBar(
    title: String,
    modifier: Modifier = Modifier,
    subtitle: String? = null,
    brandTitle: Boolean = false,
    onBack: (() -> Unit)? = null,
    actions: (@Composable RowScope.() -> Unit)? = null,
) {
    val palette = LocalStage6Palette.current
    Row(
        modifier = modifier.fillMaxWidth().height(56.dp).padding(horizontal = Stage6Space.x2),
        verticalAlignment = Alignment.CenterVertically,
    ) {
        if (onBack != null) {
            Stage6IconButton(
                icon = Icons.AutoMirrored.Outlined.ArrowBack,
                contentDescription = "返回",
                onClick = onBack,
            )
        }
        Column(Modifier.weight(1f).padding(start = if (onBack == null) Stage6Space.x2 else 0.dp)) {
            Text(
                text = title,
                style = if (brandTitle) {
                    TextStyle(fontFamily = BrandSerif, fontWeight = FontWeight.SemiBold, fontSize = Stage6FontSizes.brand.sp, color = palette.textPrimary)
                } else {
                    MaterialTheme.typography.titleMedium
                },
                color = palette.textPrimary,
                maxLines = 1,
                overflow = TextOverflow.Ellipsis,
            )
            if (subtitle != null) {
                Text(subtitle, style = MaterialTheme.typography.labelSmall, color = palette.textMuted, maxLines = 1)
            }
        }
        actions?.invoke(this)
    }
}

/** Bottom navigation item (48dp+ touch target, accent when selected). */
@Composable
fun Stage6BottomBar(
    items: List<Triple<String, ImageVector, Boolean>>,
    onSelect: (Int) -> Unit,
) {
    val palette = LocalStage6Palette.current
    Column {
        Stage6Divider()
        Row(
            modifier = Modifier.fillMaxWidth().background(palette.surface1).padding(vertical = 6.dp),
            horizontalArrangement = Arrangement.SpaceEvenly,
        ) {
            items.forEachIndexed { index, (label, icon, selected) ->
                Box(
                    modifier = Modifier
                        .weight(1f)
                        .defaultMinSize(minHeight = 56.dp)
                        .clickable { onSelect(index) },
                    contentAlignment = Alignment.Center,
                ) {
                    Column(
                        horizontalAlignment = Alignment.CenterHorizontally,
                        modifier = if (selected) {
                            Modifier
                                .background(palette.accentBg, Stage6Corners.tag())
                                .padding(horizontal = 16.dp, vertical = 4.dp)
                        } else {
                            Modifier.padding(horizontal = 16.dp, vertical = 4.dp)
                        },
                    ) {
                        Icon(
                            imageVector = icon,
                            contentDescription = label,
                            tint = if (selected) palette.accent else palette.textMuted,
                            modifier = Modifier.size(20.dp),
                        )
                        Spacer(Modifier.height(2.dp))
                        Text(
                            text = label,
                            style = MaterialTheme.typography.labelSmall,
                            color = if (selected) palette.accent else palette.textMuted,
                        )
                    }
                }
            }
        }
    }
}


/**
 * Small ⓘ info button (Fieldnote): tap toggles a floating explanation bubble next to
 * the item; tapping anywhere else or the same button dismisses it. Keeps long
 * descriptions out of the main page flow.
 */
@Composable
fun Stage6InfoButton(text: String, modifier: Modifier = Modifier) {
    val palette = LocalStage6Palette.current
    var expanded by remember { mutableStateOf(false) }
    Box(modifier) {
        Box(
            modifier = Modifier
                .size(26.dp)
                .clickable { expanded = !expanded },
            contentAlignment = Alignment.Center,
        ) {
            Icon(
                imageVector = Icons.Outlined.Info,
                contentDescription = "详情",
                tint = palette.textMuted,
                modifier = Modifier.size(15.dp),
            )
        }
        DropdownMenu(
            expanded = expanded,
            onDismissRequest = { expanded = false },
            containerColor = palette.surface1,
        ) {
            Text(
                text = text,
                modifier = Modifier.widthIn(max = 280.dp).padding(horizontal = 14.dp, vertical = 10.dp),
                style = MaterialTheme.typography.bodySmall,
                color = palette.textPrimary,
            )
        }
    }
}
