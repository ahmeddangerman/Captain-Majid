package org.captain.classic

import android.content.Context
import android.graphics.Canvas
import android.graphics.Color
import android.graphics.Paint
import android.graphics.RectF
import android.text.Layout
import android.text.StaticLayout
import android.text.TextDirectionHeuristics
import android.text.TextPaint
import android.text.TextUtils
import java.util.Locale
import kotlin.math.max
import kotlin.math.min
import kotlin.math.ceil

/** Input is Unicode in logical order. Android alone performs shaping and bidi. */
class ArabicRtlTextBridge(private val context: Context) {
    private val paint = TextPaint(Paint.ANTI_ALIAS_FLAG).apply { color = Color.WHITE }
    private var layout: StaticLayout? = null
    private var padding = 0f
    var panelHeightPx: Int = 0
        private set

    fun setText(logicalText: String, widthPx: Int, rightToLeft: Boolean, languageTag: String, maxHeightPx: Int) {
        val metrics = context.resources.displayMetrics
        val available = max(1, maxHeightPx)
        padding = min(6f * metrics.density, (available - 1f) / 4f)
        paint.textSize = 17f * metrics.scaledDensity
        paint.textLocale = Locale.forLanguageTag(languageTag)
        val textWidth = max(1, widthPx - (2f * padding).toInt())

        fun build(lines: Int): StaticLayout =
            StaticLayout.Builder.obtain(logicalText, 0, logicalText.length, paint, textWidth)
                .setTextDirection(if (rightToLeft) TextDirectionHeuristics.RTL else TextDirectionHeuristics.LTR)
                .setAlignment(Layout.Alignment.ALIGN_NORMAL)
                .setIncludePad(true)
                .setBreakStrategy(Layout.BREAK_STRATEGY_HIGH_QUALITY)
                .setHyphenationFrequency(Layout.HYPHENATION_FREQUENCY_NONE)
                .setLineSpacing(2f * metrics.density, 1.05f)
                .setMaxLines(lines)
                .setEllipsize(TextUtils.TruncateAt.END)
                .build()

        val contentHeight = max(1, (available - 2f * padding).toInt())
        var firstLine = build(1)
        // The native banner height is physical pixels, so it cannot cap sp text.
        // Expand into the free space; fit only if even one complete line cannot fit.
        repeat(8) {
            if (firstLine.height > contentHeight) {
                paint.textSize *= contentHeight.toFloat() / firstLine.height * 0.95f
                firstLine = build(1)
            }
        }
        if (firstLine.height > contentHeight) {
            layout = null
            panelHeightPx = 0
            return
        }
        val full = build(Int.MAX_VALUE)
        var visibleLines = min(full.lineCount, full.getLineForVertical(contentHeight) + 1).coerceAtLeast(1)
        var current = build(visibleLines)
        while (visibleLines > 1 && current.height > contentHeight) {
            visibleLines -= 1
            current = build(visibleLines)
        }
        layout = current
        panelHeightPx = min(available, ceil(current.height + 2f * padding).toInt())
    }

    fun draw(canvas: Canvas, bounds: RectF) {
        val current = layout ?: return
        val saved = canvas.save()
        canvas.clipRect(bounds)
        canvas.translate(bounds.left + padding, bounds.top + padding)
        current.draw(canvas)
        canvas.restoreToCount(saved)
    }
}
