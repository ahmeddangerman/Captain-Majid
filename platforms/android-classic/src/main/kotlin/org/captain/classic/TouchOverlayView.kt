package org.captain.classic

import android.content.Context
import android.graphics.Canvas
import android.graphics.Color
import android.graphics.Paint
import android.graphics.Rect
import android.graphics.RectF
import android.os.Build
import android.view.MotionEvent
import android.view.View
import android.view.WindowInsets
import kotlin.math.max
import kotlin.math.min

/** Draw and hit-test coordinates are the same measured View pixels, never dp. */
class TouchOverlayView(
    context: Context,
    private val logicalText: String,
    private val languageTag: String,
    private val layoutMode: Int,
    private val leftHanded: Boolean
) : View(context) {
    companion object {
        private const val GEOMETRY_WORDS = 35
        private const val SCHEMA_VERSION = 1
        private const val DOWN = 0
        private const val MOVE = 1
        private const val UP = 2
        private const val CANCEL = 3
    }

    private val rtl = languageTag == "ar"
    private val safeInsets = Rect()
    private val paint = Paint(Paint.ANTI_ALIAS_FLAG)
    private val textBridge = ArabicRtlTextBridge(context)
    private var geometry = IntArray(0)
    private var lastRequest = IntArray(0)
    private var dialogueBounds = RectF()
    private var buttons = 0

    init {
        setWillNotDraw(false)
        isClickable = true
        layoutDirection = if (rtl) LAYOUT_DIRECTION_RTL else LAYOUT_DIRECTION_LTR
        textDirection = if (rtl) TEXT_DIRECTION_RTL else TEXT_DIRECTION_LTR
        contentDescription = logicalText
        setOnApplyWindowInsetsListener { _, insets ->
            refreshLayout()
            insets // Do not consume insets needed by SDL or sibling views.
        }
    }

    @Suppress("DEPRECATION")
    private fun updateSafeInsets(insets: WindowInsets) {
        val windowBars = Rect()
        if (Build.VERSION.SDK_INT >= 30) {
            val bars = insets.getInsets(WindowInsets.Type.systemBars() or WindowInsets.Type.displayCutout())
            windowBars.set(bars.left, bars.top, bars.right, bars.bottom)
        } else {
            windowBars.set(insets.systemWindowInsetLeft, insets.systemWindowInsetTop,
                insets.systemWindowInsetRight, insets.systemWindowInsetBottom)
            if (Build.VERSION.SDK_INT >= 28) {
                insets.displayCutout?.let { cutout ->
                    windowBars.set(max(windowBars.left, cutout.safeInsetLeft),
                        max(windowBars.top, cutout.safeInsetTop),
                        max(windowBars.right, cutout.safeInsetRight),
                        max(windowBars.bottom, cutout.safeInsetBottom))
                }
            }
        }
        // Use unconsumed ROOT insets and convert their overlap into this View.
        // A parent may already have fitted system bars; do not inset them twice.
        val location = IntArray(2)
        val rootLocation = IntArray(2)
        getLocationInWindow(location)
        rootView.getLocationInWindow(rootLocation)
        val x = location[0] - rootLocation[0]
        val y = location[1] - rootLocation[1]
        safeInsets.set(
            max(0, windowBars.left - x), max(0, windowBars.top - y),
            max(0, windowBars.right - (rootView.width - x - width)),
            max(0, windowBars.bottom - (rootView.height - y - height))
        )
    }

    override fun onAttachedToWindow() {
        super.onAttachedToWindow()
        requestApplyInsets()
    }

    override fun onSizeChanged(w: Int, h: Int, oldw: Int, oldh: Int) {
        super.onSizeChanged(w, h, oldw, oldh)
        refreshLayout()
    }

    fun refreshLayout() {
        val windowInsets = rootWindowInsets
        if (windowInsets != null) updateSafeInsets(windowInsets)
        else safeInsets.set(0, 0, 0, 0)
        val request = intArrayOf(width, height, safeInsets.left, safeInsets.top, safeInsets.right, safeInsets.bottom)
        if (!lastRequest.contentEquals(request)) {
            // Native configure atomically drops old captures, including at size zero.
            geometry = nativeConfigure(width, height, safeInsets.left, safeInsets.top,
                safeInsets.right, safeInsets.bottom, layoutMode, rtl, leftHanded)
            lastRequest = request
            buttons = 0
        }
        if (geometry.size != GEOMETRY_WORDS || geometry[0] != SCHEMA_VERSION) {
            geometry = IntArray(0)
            dialogueBounds = RectF()
        } else {
            val anchor = rectangle(31)
            val safeBottom = geometry[3] + geometry[5]
            val controlsTop = min(geometry[16], min(geometry[20], geometry[24]))
            val maxPanelHeight = max(1, min(safeBottom, controlsTop) - anchor.top.toInt() - 2)
            textBridge.setText(logicalText, geometry[33], rtl, languageTag, maxPanelHeight)
            dialogueBounds = RectF(anchor.left, anchor.top, anchor.right,
                anchor.top + textBridge.panelHeightPx)
        }
        invalidate()
    }

    fun releaseAllPointers() {
        nativeReset()
        buttons = 0
        invalidate()
    }

    override fun onDetachedFromWindow() {
        releaseAllPointers()
        super.onDetachedFromWindow()
    }

    private fun sendPointer(action: Int, event: MotionEvent, index: Int) {
        val x = event.getX(index)
        val y = event.getY(index)
        if (x.isFinite() && y.isFinite()) {
            buttons = nativePointer(action, event.getPointerId(index), x.toInt(), y.toInt())
        } else {
            buttons = nativePointer(CANCEL, event.getPointerId(index), 0, 0)
        }
    }

    private fun moveOtherPointers(event: MotionEvent) {
        for (index in 0 until event.pointerCount) {
            if (index != event.actionIndex) sendPointer(MOVE, event, index)
        }
    }

    override fun onTouchEvent(event: MotionEvent): Boolean {
        when (event.actionMasked) {
            MotionEvent.ACTION_DOWN, MotionEvent.ACTION_POINTER_DOWN -> {
                parent?.requestDisallowInterceptTouchEvent(true)
                if (event.actionMasked == MotionEvent.ACTION_DOWN) releaseAllPointers()
                moveOtherPointers(event)
                if (geometry.isNotEmpty()) sendPointer(DOWN, event, event.actionIndex)
            }
            MotionEvent.ACTION_MOVE -> {
                for (index in 0 until event.pointerCount) sendPointer(MOVE, event, index)
            }
            MotionEvent.ACTION_UP, MotionEvent.ACTION_POINTER_UP -> {
                moveOtherPointers(event)
                sendPointer(UP, event, event.actionIndex)
                if (event.actionMasked == MotionEvent.ACTION_UP) {
                    parent?.requestDisallowInterceptTouchEvent(false)
                    performClick()
                }
            }
            MotionEvent.ACTION_CANCEL -> {
                for (index in 0 until event.pointerCount) sendPointer(CANCEL, event, index)
                releaseAllPointers()
                parent?.requestDisallowInterceptTouchEvent(false)
            }
        }
        invalidate()
        // Own the entire sequence; SDL must not also dispatch these touch events.
        return true
    }

    override fun performClick(): Boolean {
        super.performClick()
        return true
    }

    private fun rectangle(offset: Int): RectF = RectF(
        geometry[offset].toFloat(), geometry[offset + 1].toFloat(),
        (geometry[offset] + geometry[offset + 2]).toFloat(),
        (geometry[offset + 1] + geometry[offset + 3]).toFloat()
    )

    private fun controlColor(pressed: Boolean) {
        paint.style = Paint.Style.FILL
        paint.color = if (pressed) Color.rgb(245, 193, 80) else Color.rgb(45, 67, 92)
        paint.alpha = (geometry[1] * 255 / 1000).coerceIn(0, 255)
    }

    private fun label(canvas: Canvas, text: String, x: Float, y: Float) {
        paint.color = Color.WHITE
        paint.alpha = 255
        paint.textSize = 13f * resources.displayMetrics.scaledDensity
        paint.textAlign = Paint.Align.CENTER
        canvas.drawText(text, x, y - (paint.ascent() + paint.descent()) / 2f, paint)
    }

    override fun onDraw(canvas: Canvas) {
        super.onDraw(canvas)
        if (geometry.size != GEOMETRY_WORDS) return
        val circleOffsets = intArrayOf(6, 9, 12)
        val circleMasks = intArrayOf(0x0f, 0x80, 0x40)
        val circleLabels = arrayOf("+", "A", "B")
        for (i in circleOffsets.indices) {
            val offset = circleOffsets[i]
            val x = geometry[offset].toFloat()
            val y = geometry[offset + 1].toFloat()
            controlColor(buttons and circleMasks[i] != 0)
            canvas.drawCircle(x, y, geometry[offset + 2].toFloat(), paint)
            label(canvas, circleLabels[i], x, y)
        }
        val rectangleOffsets = intArrayOf(15, 19, 23)
        val rectangleMasks = intArrayOf(0x10, 0x20, 0x100)
        val rectangleLabels = arrayOf("START", "SEL", "MENU")
        for (i in rectangleOffsets.indices) {
            val bounds = rectangle(rectangleOffsets[i])
            controlColor(buttons and rectangleMasks[i] != 0)
            canvas.drawRoundRect(bounds, 8f, 8f, paint)
            label(canvas, rectangleLabels[i], bounds.centerX(), bounds.centerY())
        }
        paint.color = Color.argb(225, 13, 21, 34)
        canvas.drawRect(dialogueBounds, paint)
        textBridge.draw(canvas, dialogueBounds)
    }

    private external fun nativeConfigure(
        width: Int, height: Int, left: Int, top: Int, right: Int, bottom: Int,
        mode: Int, rtl: Boolean, leftHanded: Boolean
    ): IntArray
    private external fun nativePointer(action: Int, pointerId: Int, x: Int, y: Int): Int
    private external fun nativeReset(): Unit
}
