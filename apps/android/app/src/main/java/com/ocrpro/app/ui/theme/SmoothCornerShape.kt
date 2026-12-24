package com.ocrpro.app.ui.theme

import androidx.compose.ui.geometry.Rect
import androidx.compose.ui.geometry.Size
import androidx.compose.ui.graphics.Outline
import androidx.compose.ui.graphics.Path
import androidx.compose.ui.graphics.Shape
import androidx.compose.ui.unit.Density
import androidx.compose.ui.unit.Dp
import androidx.compose.ui.unit.LayoutDirection
import androidx.compose.ui.unit.dp
import kotlin.math.cos
import kotlin.math.pow
import kotlin.math.sin

/**
 * SmoothCornerShape — superelliptic (squircle) corner shape with continuous
 * curvature (stage 6 plan §3.4).
 *
 * Corners follow |x/R|^n + |y/R|^n = 1 (n = 4.2): the curvature approaches zero
 * at the tangent points, so the curve flows into straight edges without a kink.
 * Fill and stroke receive the same Outline.Generic path, so a card's background
 * and border always share one curvature.
 */
class SmoothCornerShape(private val radius: Dp) : Shape {
    override fun createOutline(size: Size, layoutDirection: LayoutDirection, density: Density): Outline {
        val r = with(density) { radius.toPx() }.coerceAtMost(minOf(size.width, size.height) / 2f)
        if (r <= 0.5f) return Outline.Rectangle(Rect(0f, 0f, size.width, size.height))
        return Outline.Generic(buildSquirclePath(size.width, size.height, r))
    }

    override fun equals(other: Any?): Boolean = other is SmoothCornerShape && other.radius == radius
    override fun hashCode(): Int = radius.hashCode()
}

private const val SQUIRCLE_EXPONENT = 4.2f
private const val CORNER_SEGMENTS = 10

/** Builds a clockwise squircle-cornered rounded rectangle path. */
internal fun buildSquirclePath(width: Float, height: Float, radius: Float): Path {
    val path = Path()
    val r = radius
    val p = 2f / SQUIRCLE_EXPONENT
    fun powP(value: Double): Float = value.toFloat().pow(p)

    fun drawArc(points: List<Pair<Float, Float>>) {
        path.lineTo(points[0].first, points[0].second)
        for (i in 0 until points.size - 1) {
            val a = points[i]
            val b = points[i + 1]
            path.quadraticBezierTo(a.first, a.second, (a.first + b.first) / 2f, (a.second + b.second) / 2f)
        }
        path.lineTo(points.last().first, points.last().second)
    }

    path.moveTo(0f, 0f)
    path.lineTo(r, 0f)
    // top-left: (r, 0) -> (0, r)
    drawArc((0..CORNER_SEGMENTS).map { i ->
        val t = (Math.PI / 2.0) * i / CORNER_SEGMENTS
        Pair(r - r * powP(sin(t)), r - r * powP(cos(t)))
    })
    path.lineTo(0f, height - r)
    // bottom-left: (0, h-r) -> (r, h)
    drawArc((0..CORNER_SEGMENTS).map { i ->
        val t = (Math.PI / 2.0) * i / CORNER_SEGMENTS
        Pair(r - r * powP(cos(t)), height - r + r * powP(sin(t)))
    })
    path.lineTo(width - r, height)
    // bottom-right: (w-r, h) -> (w, h-r)
    drawArc((0..CORNER_SEGMENTS).map { i ->
        val t = (Math.PI / 2.0) * i / CORNER_SEGMENTS
        Pair(width - r + r * powP(sin(t)), height - r + r * powP(cos(t)))
    })
    path.lineTo(width, r)
    // top-right: (w, r) -> (w-r, 0)
    drawArc((0..CORNER_SEGMENTS).map { i ->
        val t = (Math.PI / 2.0) * i / CORNER_SEGMENTS
        Pair(width - r + r * powP(cos(t)), r - r * powP(sin(t)))
    })
    path.lineTo(r, 0f)
    path.close()
    return path
}

/** Stage-6 corner scale (plan §3.4). */
object Stage6Corners {
    val Tag: Dp = 999.dp
    val Field: Dp = 11.dp
    val Button: Dp = 13.dp
    val Card: Dp = 18.dp
    val Dialog: Dp = 22.dp
    val Panel: Dp = 22.dp
    val Sheet: Dp = 26.dp
    val Paper: Dp = 6.dp

    fun tag() = SmoothCornerShape(Tag)
    fun field() = SmoothCornerShape(Field)
    fun button() = SmoothCornerShape(Button)
    fun card() = SmoothCornerShape(Card)
    fun dialog() = SmoothCornerShape(Dialog)
    fun panel() = SmoothCornerShape(Panel)
    fun sheet() = SmoothCornerShape(Sheet)
    fun paper() = SmoothCornerShape(Paper)
}
