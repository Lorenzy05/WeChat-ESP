package com.example.pockettermchat

import android.content.Context
import android.graphics.Canvas
import android.graphics.Paint
import android.graphics.Typeface
import android.util.AttributeSet
import android.util.TypedValue
import android.view.View

class AvatarClusterView @JvmOverloads constructor(
    context: Context,
    attrs: AttributeSet? = null,
    defStyleAttr: Int = 0
) : View(context, attrs, defStyleAttr) {

    private val members = listOf("ZhengYi", "ZhengRong", "XiangChen", "WeiChen")
        .map { MemberDirectory.profile(it) }

    private val density = resources.displayMetrics.density
    private val avatarTextSize = TypedValue.applyDimension(
        TypedValue.COMPLEX_UNIT_SP,
        10.5f,
        resources.displayMetrics
    )
    private val diameter = 35f * density
    private val overlap = 9f * density
    private val strokeWidth = 2.5f * density

    private val fillPaint = Paint(Paint.ANTI_ALIAS_FLAG)
    private val textPaint = Paint(Paint.ANTI_ALIAS_FLAG).apply {
        textAlign = Paint.Align.CENTER
        typeface = Typeface.create("sans-serif", Typeface.BOLD)
        textSize = avatarTextSize
    }

    override fun onMeasure(widthMeasureSpec: Int, heightMeasureSpec: Int) {
        val desiredWidth = (diameter * members.size - overlap * (members.size - 1) + strokeWidth * 2).toInt()
        val desiredHeight = (diameter + strokeWidth * 2).toInt()
        setMeasuredDimension(
            resolveSize(desiredWidth, widthMeasureSpec),
            resolveSize(desiredHeight, heightMeasureSpec)
        )
    }

    override fun onDraw(canvas: Canvas) {
        super.onDraw(canvas)

        val centerY = height / 2f
        var centerX = strokeWidth + diameter / 2f

        members.forEach { profile ->
            fillPaint.style = Paint.Style.FILL
            fillPaint.color = profile.background
            canvas.drawCircle(centerX, centerY, diameter / 2f, fillPaint)

            fillPaint.style = Paint.Style.STROKE
            fillPaint.strokeWidth = strokeWidth
            fillPaint.color = 0xFFFBF6EF.toInt()
            canvas.drawCircle(centerX, centerY, diameter / 2f - strokeWidth / 2f, fillPaint)

            textPaint.color = profile.foreground
            val metrics = textPaint.fontMetrics
            val baseline = centerY - (metrics.ascent + metrics.descent) / 2f
            canvas.drawText(profile.initials, centerX, baseline, textPaint)

            centerX += diameter - overlap
        }
    }
}
