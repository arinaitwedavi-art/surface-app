package app.surface.link

import android.content.Context
import android.graphics.Canvas
import android.graphics.Color
import android.graphics.Paint
import android.graphics.RectF
import android.util.AttributeSet
import android.view.MotionEvent
import android.view.View
import kotlin.math.max
import kotlin.math.min
import kotlin.math.roundToInt

/** Flat palette shared with the desktop app. */
object Palette {
    val bg = Color.parseColor("#050709")
    val panel = Color.parseColor("#0B0F12")
    val panelAlt = Color.parseColor("#12181D")
    val line = Color.parseColor("#1A2228")
    val text = Color.parseColor("#E7EDF0")
    val dim = Color.parseColor("#76838A")
    val accent = Color.parseColor("#2DD4BF")

    val widgetColours = intArrayOf(
        Color.parseColor("#2DD4BF"),
        Color.parseColor("#60A5FA"),
        Color.parseColor("#A78BFA"),
        Color.parseColor("#FBBF24"),
        Color.parseColor("#F472B6"),
        Color.parseColor("#94A3B8"),
        Color.parseColor("#4ADE80"),
        Color.parseColor("#22D3EE"),
        Color.parseColor("#FB923C"),
        Color.parseColor("#F87171")
    )
}

private fun dp(context: Context, value: Float) = value * context.resources.displayMetrics.density

/** Vertical liquid-tank fader: a solid column of colour rising to the value. */
class FaderView(context: Context, attrs: AttributeSet? = null) : View(context, attrs) {

    var value: Float = 0f
        set(newValue) {
            field = newValue.coerceIn(0f, 1f)
            invalidate()
        }

    var label: String = ""
        set(newValue) { field = newValue; invalidate() }

    var colour: Int = Palette.accent
        set(newValue) { field = newValue; invalidate() }

    var onValueChange: ((Float) -> Unit)? = null
    private var dragging = false

    val isAdjusting: Boolean get() = dragging

    private val paint = Paint(Paint.ANTI_ALIAS_FLAG)
    private val tankRect = RectF()

    override fun onMeasure(widthMeasureSpec: Int, heightMeasureSpec: Int) {
        val width = resolveSize((dp(context, 96f)).toInt(), widthMeasureSpec)
        val height = resolveSize((dp(context, 300f)).toInt(), heightMeasureSpec)
        setMeasuredDimension(width, height)
    }

    override fun onDraw(canvas: Canvas) {
        val w = width.toFloat()
        val h = height.toFloat()

        val top = dp(context, 22f)
        val bottom = h - dp(context, 26f)
        val tankWidth = min(dp(context, 56f), w - dp(context, 16f))
        val left = (w - tankWidth) / 2f

        tankRect.set(left, top, left + tankWidth, bottom)

        paint.color = Palette.panelAlt
        canvas.drawRoundRect(tankRect, dp(context, 10f), dp(context, 10f), paint)

        val fillTop = bottom - (bottom - top) * value

        if (bottom - fillTop > 1f) {
            paint.color = colour
            canvas.drawRoundRect(left, fillTop, left + tankWidth, bottom,
                dp(context, 10f), dp(context, 10f), paint)
        }

        paint.color = Palette.text
        paint.textSize = dp(context, 12f)
        paint.textAlign = Paint.Align.CENTER
        paint.isFakeBoldText = true
        canvas.drawText(label.ifEmpty { "" }, w / 2f, h - dp(context, 8f), paint)

        paint.isFakeBoldText = false
        paint.textSize = dp(context, 10f)
        paint.color = Palette.dim
        canvas.drawText("${(value * 100).roundToInt()}", w / 2f, dp(context, 14f), paint)
    }

    override fun onTouchEvent(event: MotionEvent): Boolean {
        when (event.actionMasked) {
            MotionEvent.ACTION_DOWN, MotionEvent.ACTION_MOVE -> {
                dragging = true
                parent?.requestDisallowInterceptTouchEvent(true)
                val top = dp(context, 22f)
                val bottom = height - dp(context, 26f)
                val newValue = ((bottom - event.y) / max(1f, bottom - top)).coerceIn(0f, 1f)
                value = newValue
                onValueChange?.invoke(newValue)
                return true
            }
            MotionEvent.ACTION_UP, MotionEvent.ACTION_CANCEL -> {
                dragging = false
                parent?.requestDisallowInterceptTouchEvent(false)
                performClick()
                return true
            }
        }
        return super.onTouchEvent(event)
    }

    override fun performClick(): Boolean = super.performClick()
}

/** Rotary control with an arc, matching the desktop knob. */
class KnobView(context: Context, attrs: AttributeSet? = null) : View(context, attrs) {

    var value: Float = 0f
        set(newValue) { field = newValue.coerceIn(0f, 1f); invalidate() }

    var label: String = ""
        set(newValue) { field = newValue; invalidate() }

    var colour: Int = Palette.accent
        set(newValue) { field = newValue; invalidate() }

    var onValueChange: ((Float) -> Unit)? = null

    private val paint = Paint(Paint.ANTI_ALIAS_FLAG).apply { style = Paint.Style.STROKE }
    private var lastY = 0f
    private var dragging = false

    val isAdjusting: Boolean get() = dragging

    override fun onMeasure(widthMeasureSpec: Int, heightMeasureSpec: Int) {
        val size = resolveSize(dp(context, 96f).toInt(), widthMeasureSpec)
        setMeasuredDimension(size, size)
    }

    override fun onDraw(canvas: Canvas) {
        val pad = dp(context, 10f)
        val size = min(width, height).toFloat()
        val arc = RectF(pad, pad, size - pad, size - pad)

        paint.strokeWidth = dp(context, 5f)
        paint.color = Palette.panelAlt
        canvas.drawArc(arc, 135f, 270f, false, paint)

        paint.color = colour
        canvas.drawArc(arc, 135f, 270f * value, false, paint)

        val angle = Math.toRadians((135f + 270f * value).toDouble())
        val cx = size / 2f
        val cy = size / 2f
        val radius = (size / 2f - pad) * 0.62f

        paint.color = Palette.text
        paint.strokeWidth = dp(context, 2.5f)
        canvas.drawLine(cx, cy,
            cx + (Math.cos(angle) * radius).toFloat(),
            cy + (Math.sin(angle) * radius).toFloat(), paint)

        paint.style = Paint.Style.FILL
        paint.color = Palette.dim
        paint.textSize = dp(context, 9f)
        paint.textAlign = Paint.Align.CENTER
        canvas.drawText(label, cx, height - dp(context, 2f), paint)
        paint.style = Paint.Style.STROKE
    }

    override fun onTouchEvent(event: MotionEvent): Boolean {
        when (event.actionMasked) {
            MotionEvent.ACTION_DOWN -> {
                lastY = event.y
                dragging = true
                return true
            }
            MotionEvent.ACTION_MOVE -> {
                val delta = (lastY - event.y) / dp(context, 140f)
                lastY = event.y
                value = (value + delta)
                onValueChange?.invoke(value)
                return true
            }
            MotionEvent.ACTION_UP -> {
                dragging = false
                performClick()
                return true
            }
            MotionEvent.ACTION_CANCEL -> {
                dragging = false
                return true
            }
        }
        return super.onTouchEvent(event)
    }

    override fun performClick(): Boolean = super.performClick()
}

/** Latching button pad. */
class PadView(context: Context, attrs: AttributeSet? = null) : View(context, attrs) {

    var on: Boolean = false
        set(newValue) { field = newValue; invalidate() }

    var label: String = ""
        set(newValue) { field = newValue; invalidate() }

    var colour: Int = Palette.accent
        set(newValue) { field = newValue; invalidate() }

    var onToggle: ((Boolean) -> Unit)? = null

    private val paint = Paint(Paint.ANTI_ALIAS_FLAG)
    private val rect = RectF()

    override fun onMeasure(widthMeasureSpec: Int, heightMeasureSpec: Int) {
        val w = resolveSize(dp(context, 110f).toInt(), widthMeasureSpec)
        val h = resolveSize(dp(context, 44f).toInt(), heightMeasureSpec)
        setMeasuredDimension(w, h)
    }

    override fun onDraw(canvas: Canvas) {
        rect.set(0f, 0f, width.toFloat(), height.toFloat())

        paint.color = if (on) colour else Palette.panelAlt
        canvas.drawRoundRect(rect, dp(context, 8f), dp(context, 8f), paint)

        paint.color = if (on) Palette.bg else Palette.text
        paint.textSize = dp(context, 12f)
        paint.textAlign = Paint.Align.CENTER
        paint.isFakeBoldText = true
        val baseline = height / 2f - (paint.descent() + paint.ascent()) / 2f
        canvas.drawText(label, width / 2f, baseline, paint)
        paint.isFakeBoldText = false
    }

    override fun onTouchEvent(event: MotionEvent): Boolean {
        if (event.actionMasked == MotionEvent.ACTION_UP) {
            on = !on
            onToggle?.invoke(on)
            performClick()
        }
        return true
    }

    override fun performClick(): Boolean = super.performClick()
}
