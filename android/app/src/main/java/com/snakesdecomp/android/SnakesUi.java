package com.snakesdecomp.android;

import android.content.Context;
import android.graphics.Canvas;
import android.graphics.Color;
import android.graphics.ColorFilter;
import android.graphics.LinearGradient;
import android.graphics.Paint;
import android.graphics.Path;
import android.graphics.PixelFormat;
import android.graphics.Rect;
import android.graphics.RectF;
import android.graphics.Shader;
import android.graphics.Typeface;
import android.graphics.drawable.Drawable;
import android.os.SystemClock;
import android.util.TypedValue;
import android.view.Gravity;
import android.view.MotionEvent;
import android.view.View;
import android.view.ViewGroup;
import android.widget.LinearLayout;
import android.widget.TextView;

/**
 * Custom-drawn UI kit reproducing the authentic Nokia N-Gage Snakes visual style:
 *   - Pitch-black void with animated 3D perspective wireframe square floor grid
 *   - Deep cobalt-indigo pointed-hexagon menu bars with full-width horizontal wing rails
 *   - Glowing periwinkle-white wireframe outlines & subtle selection pulse
 *   - Crimson segmented logo lettering + orbital teal-cyan arc + Evolver-bar progress slider
 */
public final class SnakesUi {

    public static final int BG_BLACK           = Color.rgb(0, 0, 0);
    public static final int PANEL_FILL         = Color.argb(232, 7, 7, 28);
    public static final int PANEL_BORDER       = Color.rgb(44, 50, 148);
    public static final int PANEL_TICK         = Color.rgb(122, 132, 255);

    public static final int HEX_FILL           = Color.rgb(18, 14, 104);
    public static final int HEX_FILL_PRESSED   = Color.rgb(34, 28, 168);
    public static final int HEX_FILL_DISABLED  = Color.rgb(13, 10, 68);
    public static final int HEX_STROKE         = Color.rgb(66, 74, 186);
    public static final int HEX_GLOW           = Color.rgb(156, 164, 255);
    public static final int HEX_GLOW_BRIGHT    = Color.rgb(214, 220, 255);

    public static final int TEXT_WHITE         = Color.rgb(246, 248, 255);
    public static final int TEXT_PERIWINKLE    = Color.rgb(196, 204, 255);
    public static final int TEXT_MUTED         = Color.rgb(126, 132, 190);
    public static final int TEXT_DISABLED      = Color.rgb(66, 70, 130);

    public static final int ACCENT_GREEN       = Color.rgb(62, 232, 124);
    public static final int ACCENT_CYAN        = Color.rgb(38, 196, 216);
    public static final int ACCENT_CRIMSON     = Color.rgb(188, 30, 42);
    public static final int ACCENT_CRIMSON_HI  = Color.rgb(255, 92, 108);
    public static final int ACCENT_AMBER       = Color.rgb(245, 166, 35);
    public static final int EVOLVER_BLUE       = Color.rgb(28, 66, 210);
    public static final int EVOLVER_HI         = Color.rgb(104, 148, 255);

    private SnakesUi() {}

    public static int dp(Context ctx, float v) {
        return Math.round(TypedValue.applyDimension(
                TypedValue.COMPLEX_UNIT_DIP, v, ctx.getResources().getDisplayMetrics()));
    }

    public static float dpf(Context ctx, float v) {
        return TypedValue.applyDimension(
                TypedValue.COMPLEX_UNIT_DIP, v, ctx.getResources().getDisplayMetrics());
    }

    /**
     * Animated pitch-black backdrop featuring a slowly scrolling 3D perspective wireframe
     * tile grid (matching Snakes' iconic Level 1 arena floor) and faint orbital arcs.
     */
    public static final class BackdropView extends View {
        private final Paint gridPaint = new Paint(Paint.ANTI_ALIAS_FLAG);
        private final Paint tilePaint = new Paint(Paint.ANTI_ALIAS_FLAG);
        private final Paint arcPaint  = new Paint(Paint.ANTI_ALIAS_FLAG);
        private final Paint fadePaint = new Paint();
        private final RectF arcRect   = new RectF();
        private final float density;
        private boolean animActive = false;
        private long startMs = SystemClock.uptimeMillis();
        private Shader horizonShader;
        private int lastShaderH = -1;

        public BackdropView(Context context) {
            super(context);
            this.density = context.getResources().getDisplayMetrics().density;
            gridPaint.setStyle(Paint.Style.STROKE);
            gridPaint.setStrokeWidth(1.0f * density);
            tilePaint.setStyle(Paint.Style.STROKE);
            tilePaint.setStrokeWidth(1.1f * density);
            arcPaint.setStyle(Paint.Style.STROKE);
            arcPaint.setStrokeWidth(1.5f * density);
        }

        @Override
        protected void onAttachedToWindow() {
            super.onAttachedToWindow();
            animActive = true;
            postInvalidateOnAnimation();
        }

        @Override
        protected void onDetachedFromWindow() {
            animActive = false;
            super.onDetachedFromWindow();
        }

        @Override
        protected void onVisibilityChanged(View changedView, int visibility) {
            super.onVisibilityChanged(changedView, visibility);
            animActive = (visibility == VISIBLE) && isAttachedToWindow();
            if (animActive) {
                postInvalidateOnAnimation();
            }
        }

        @Override
        protected void onDraw(Canvas canvas) {
            int w = getWidth();
            int h = getHeight();
            if (w <= 0 || h <= 0) return;

            canvas.drawColor(BG_BLACK);

            long elapsed = SystemClock.uptimeMillis() - startMs;
            float scroll = ((elapsed % 4200L) / 4200.0f);

            // Subtle upper diagonal hex/orbital wireframe watermark (dim red & teal like Snakes menu BG)
            float cx = w * 0.5f;
            float topCy = h * 0.16f;
            float ringRx = Math.min(w, h) * 0.44f;
            float ringRy = ringRx * 0.38f;
            canvas.save();
            canvas.rotate(-14f, cx, topCy);
            arcRect.set(cx - ringRx, topCy - ringRy, cx + ringRx, topCy + ringRy);
            arcPaint.setColor(Color.argb(34, 38, 196, 216));
            canvas.drawArc(arcRect, -22f, 210f, false, arcPaint);
            arcRect.inset(8f * density, 5f * density);
            arcPaint.setColor(Color.argb(26, 178, 28, 38));
            canvas.drawArc(arcRect, 145f, 195f, false, arcPaint);
            canvas.restore();

            // 3D perspective wireframe floor grid (horizon at 46% height, fading cleanly into black)
            float horizonY = h * 0.46f;
            float floorH = h - horizonY;
            if (floorH > 20f) {
                // Perspective horizontal rows (exponential depth spacing like 3D plane z = k / depth)
                int numRows = 14;
                for (int i = 0; i < numRows; i++) {
                    float depth = (i + (1.0f - scroll)) / (float) numRows; // 0 (horizon) .. 1 (near)
                    if (depth <= 0.03f) continue;
                    float y = horizonY + floorH * (depth * depth);
                    int alpha = Math.min(115, Math.max(8, Math.round(depth * depth * 120f)));
                    gridPaint.setColor(Color.argb(alpha, 96, 108, 196));
                    canvas.drawLine(0f, y, w, y, gridPaint);
                }

                // Radiating perspective columns
                int halfCols = 9;
                float spread = w * 0.135f;
                for (int c = -halfCols; c <= halfCols; c++) {
                    float xTop = cx + c * (spread * 0.24f);
                    float xBot = cx + c * (spread * 1.95f);
                    int alpha = Math.max(24, 96 - Math.abs(c) * 8);
                    gridPaint.setColor(Color.argb(alpha, 88, 100, 188));
                    canvas.drawLine(xTop, horizonY, xBot, h, gridPaint);
                }

                // Horizon fog fade mask so the wireframe grid melts seamlessly into pitch black
                if (lastShaderH != h) {
                    lastShaderH = h;
                    horizonShader = new LinearGradient(
                            0f, horizonY - 4f, 0f, horizonY + floorH * 0.42f,
                            new int[] { BG_BLACK, Color.argb(210, 0, 0, 0), Color.TRANSPARENT },
                            new float[] { 0f, 0.35f, 1f },
                            Shader.TileMode.CLAMP);
                    fadePaint.setShader(horizonShader);
                }
                canvas.drawRect(0f, horizonY - 4f, w, horizonY + floorH * 0.45f, fadePaint);
            }

            if (animActive) {
                postInvalidateDelayed(33L); // ~30fps smooth ambient floor drift, ultra-low CPU
            }
        }
    }

    /**
     * Custom vector header reproducing Snakes' signature crimson segmented title block,
     * orbital teal-cyan ring accent, and crisp white N-Gage HD subtitle.
     */
    public static final class LogoHeaderView extends View {
        private final Paint paint = new Paint(Paint.ANTI_ALIAS_FLAG);
        private final Paint strokePaint = new Paint(Paint.ANTI_ALIAS_FLAG);
        private final Paint textPaint = new Paint(Paint.ANTI_ALIAS_FLAG);
        private final Paint subPaint = new Paint(Paint.ANTI_ALIAS_FLAG);
        private final Path hexPath = new Path();
        private final RectF oval = new RectF();
        private final float density;

        public LogoHeaderView(Context context) {
            super(context);
            this.density = context.getResources().getDisplayMetrics().density;

            strokePaint.setStyle(Paint.Style.STROKE);

            textPaint.setTypeface(Typeface.create(Typeface.SANS_SERIF, Typeface.BOLD));
            textPaint.setTextAlign(Paint.Align.CENTER);
            textPaint.setLetterSpacing(0.16f);

            subPaint.setTypeface(Typeface.create(Typeface.MONOSPACE, Typeface.BOLD));
            subPaint.setTextAlign(Paint.Align.CENTER);
            subPaint.setLetterSpacing(0.18f);
        }

        @Override
        protected void onMeasure(int widthMeasureSpec, int heightMeasureSpec) {
            int w = MeasureSpec.getSize(widthMeasureSpec);
            int h = Math.round(96f * density);
            setMeasuredDimension(w, resolveSize(h, heightMeasureSpec));
        }

        @Override
        protected void onDraw(Canvas canvas) {
            int w = getWidth();
            int h = getHeight();
            if (w <= 0 || h <= 0) return;

            float cx = w * 0.5f;
            float cy = h * 0.42f;

            // Teal-cyan orbital ring behind title (echoing the Snakes title emblem)
            float rx = Math.min(w * 0.40f, 152f * density);
            float ry = 26f * density;
            canvas.save();
            canvas.rotate(-11f, cx, cy);
            oval.set(cx - rx, cy - ry, cx + rx, cy + ry);
            strokePaint.setColor(Color.argb(110, 38, 196, 216));
            strokePaint.setStrokeWidth(4.5f * density);
            canvas.drawArc(oval, 150f, 235f, false, strokePaint);
            strokePaint.setColor(Color.argb(215, 118, 234, 248));
            strokePaint.setStrokeWidth(1.5f * density);
            canvas.drawArc(oval, 158f, 215f, false, strokePaint);
            canvas.restore();

            // Horizontal cobalt rail accent running behind emblem
            float railY = cy + 2f * density;
            paint.setStyle(Paint.Style.FILL);
            paint.setColor(Color.argb(150, 18, 14, 104));
            canvas.drawRect(0f, railY - 2.5f * density, w, railY + 2.5f * density, paint);
            strokePaint.setColor(Color.argb(130, 120, 130, 255));
            strokePaint.setStrokeWidth(0.9f * density);
            canvas.drawLine(0f, railY - 2.5f * density, w, railY - 2.5f * density, strokePaint);
            canvas.drawLine(0f, railY + 2.5f * density, w, railY + 2.5f * density, strokePaint);

            // Title text: crimson segmented block body + crisp wireframe rim
            float titleSize = Math.min(34f * density, w * 0.095f);
            textPaint.setTextSize(titleSize);
            float textY = cy + titleSize * 0.34f;

            // Dark halo backdrop behind letters
            textPaint.setStyle(Paint.Style.STROKE);
            textPaint.setStrokeWidth(6f * density);
            textPaint.setColor(Color.argb(220, 0, 0, 0));
            canvas.drawText("SNAKES", cx - 18f * density, textY, textPaint);

            // Crimson fill
            textPaint.setStyle(Paint.Style.FILL);
            textPaint.setColor(Color.rgb(194, 26, 36));
            canvas.drawText("SNAKES", cx - 18f * density, textY, textPaint);

            // Crisp bright inner wireframe stroke
            textPaint.setStyle(Paint.Style.STROKE);
            textPaint.setStrokeWidth(1.3f * density);
            textPaint.setColor(Color.rgb(255, 164, 170));
            canvas.drawText("SNAKES", cx - 18f * density, textY, textPaint);

            // Pointed-hex "HD" badge next to SNAKES
            float titleW = textPaint.measureText("SNAKES");
            float bx = cx - 18f * density + titleW * 0.5f + 22f * density;
            float by = cy - 1f * density;
            float bw = 34f * density;
            float bh = 22f * density;
            float bevel = 7f * density;
            hexPath.reset();
            hexPath.moveTo(bx - bw * 0.5f + bevel, by - bh * 0.5f);
            hexPath.lineTo(bx + bw * 0.5f - bevel, by - bh * 0.5f);
            hexPath.lineTo(bx + bw * 0.5f, by);
            hexPath.lineTo(bx + bw * 0.5f - bevel, by + bh * 0.5f);
            hexPath.lineTo(bx - bw * 0.5f + bevel, by + bh * 0.5f);
            hexPath.lineTo(bx - bw * 0.5f, by);
            hexPath.close();

            paint.setStyle(Paint.Style.FILL);
            paint.setColor(HEX_FILL);
            canvas.drawPath(hexPath, paint);
            strokePaint.setColor(HEX_GLOW);
            strokePaint.setStrokeWidth(1.5f * density);
            canvas.drawPath(hexPath, strokePaint);

            subPaint.setTextSize(11.5f * density);
            subPaint.setColor(TEXT_WHITE);
            subPaint.setLetterSpacing(0.08f);
            canvas.drawText("HD", bx, by + 4.2f * density, subPaint);

            // Subtitle below logo
            subPaint.setTextSize(10.5f * density);
            subPaint.setLetterSpacing(0.20f);
            subPaint.setColor(TEXT_PERIWINKLE);
            canvas.drawText("NOKIA N-GAGE & SYMBIAN S60  //  HD PORT", cx, h - 10f * density, subPaint);
        }
    }

    /**
     * Chamfered dark-indigo wireframe panel matching Snakes' sharp geometric HUD & menus.
     */
    public static final class ChamferedPanelDrawable extends Drawable {
        private final Paint fillPaint = new Paint(Paint.ANTI_ALIAS_FLAG);
        private final Paint strokePaint = new Paint(Paint.ANTI_ALIAS_FLAG);
        private final Paint accentPaint = new Paint(Paint.ANTI_ALIAS_FLAG);
        private final Path path = new Path();
        private final float chamferPx;
        private final float strokePx;
        private final int accentColor;

        public ChamferedPanelDrawable(Context ctx, int fillColor, int borderColor, int accentColor, float chamferDp) {
            this.chamferPx = dpf(ctx, chamferDp);
            this.strokePx = dpf(ctx, 1.3f);
            this.accentColor = accentColor;

            fillPaint.setStyle(Paint.Style.FILL);
            fillPaint.setColor(fillColor);

            strokePaint.setStyle(Paint.Style.STROKE);
            strokePaint.setColor(borderColor);
            strokePaint.setStrokeWidth(strokePx);

            accentPaint.setStyle(Paint.Style.STROKE);
            accentPaint.setColor(accentColor);
            accentPaint.setStrokeWidth(dpf(ctx, 2.0f));
        }

        @Override
        public void draw(Canvas canvas) {
            Rect b = getBounds();
            if (b.isEmpty()) return;
            float ins = strokePx * 0.6f;
            float l = b.left + ins;
            float t = b.top + ins;
            float r = b.right - ins;
            float bot = b.bottom - ins;
            float c = Math.min(chamferPx, Math.min((r - l) * 0.25f, (bot - t) * 0.25f));

            path.reset();
            path.moveTo(l + c, t);
            path.lineTo(r - c, t);
            path.lineTo(r, t + c);
            path.lineTo(r, bot - c);
            path.lineTo(r - c, bot);
            path.lineTo(l + c, bot);
            path.lineTo(l, bot - c);
            path.lineTo(l, t + c);
            path.close();

            canvas.drawPath(path, fillPaint);
            canvas.drawPath(path, strokePaint);

            if (accentColor != 0) {
                // Crisp glowing top & bottom corner accents echoing Snakes' wireframe framing
                float tick = Math.min(c * 1.9f, (r - l) * 0.16f);
                canvas.drawLine(l + c, t, l + c + tick, t, accentPaint);
                canvas.drawLine(r - c - tick, t, r - c, t, accentPaint);
                canvas.drawLine(l + c, bot, l + c + tick, bot, accentPaint);
                canvas.drawLine(r - c - tick, bot, r - c, bot, accentPaint);
            }
        }

        @Override public void setAlpha(int alpha) { fillPaint.setAlpha(alpha); strokePaint.setAlpha(alpha); }
        @Override public void setColorFilter(ColorFilter cf) { fillPaint.setColorFilter(cf); strokePaint.setColorFilter(cf); }
        @Override public int getOpacity() { return PixelFormat.TRANSLUCENT; }
    }

    /**
     * Authentic Snakes pointed-hexagon menu button WITH full-width horizontal side-wing rails!
     * Directly mirrors CMenuItem::Draw() from the real game:
     *   =======<  START NEW GAME  >=======
     */
    public static final class HexBarButton extends View {
        public enum Style {
            PRIMARY,    // Selected Snakes menu item: glowing periwinkle outline + cobalt fill
            SECONDARY,  // Standard Snakes menu item: deep cobalt fill + crisp outline
            CYAN,       // Orbital cyan wireframe highlight
            DANGER      // Crimson-red destructive action
        }

        private final Paint fillPaint = new Paint(Paint.ANTI_ALIAS_FLAG);
        private final Paint strokePaint = new Paint(Paint.ANTI_ALIAS_FLAG);
        private final Paint glowPaint = new Paint(Paint.ANTI_ALIAS_FLAG);
        private final Paint textPaint = new Paint(Paint.ANTI_ALIAS_FLAG);
        private final Path shapePath = new Path();
        private final float density;

        private String text = "";
        private Style style = Style.SECONDARY;
        private boolean showRails = true;
        private boolean pressedVisual = false;
        private float barHeightDp = 44f;

        public HexBarButton(Context context, String label, Style style) {
            super(context);
            this.density = context.getResources().getDisplayMetrics().density;
            this.text = label;
            this.style = style;

            fillPaint.setStyle(Paint.Style.FILL);
            strokePaint.setStyle(Paint.Style.STROKE);
            strokePaint.setStrokeJoin(Paint.Join.MITER);
            glowPaint.setStyle(Paint.Style.STROKE);
            glowPaint.setStrokeJoin(Paint.Join.MITER);

            textPaint.setTypeface(Typeface.create(Typeface.SANS_SERIF, Typeface.BOLD));
            textPaint.setTextAlign(Paint.Align.CENTER);
            textPaint.setLetterSpacing(0.05f);

            setClickable(true);
            setFocusable(true);
        }

        public void setText(String label) {
            this.text = label != null ? label : "";
            invalidate();
        }

        public void setStyle(Style style) {
            this.style = style;
            invalidate();
        }

        public void setShowRails(boolean rails) {
            this.showRails = rails;
            invalidate();
        }

        public void setBarHeightDp(float hDp) {
            this.barHeightDp = hDp;
            requestLayout();
        }

        @Override
        protected void onMeasure(int widthMeasureSpec, int heightMeasureSpec) {
            int desiredH = Math.round(barHeightDp * density);
            int minW = Math.round(120f * density);
            int w = resolveSize(minW, widthMeasureSpec);
            int h = resolveSize(desiredH, heightMeasureSpec);
            setMeasuredDimension(w, h);
        }

        @Override
        public boolean onTouchEvent(MotionEvent event) {
            if (!isEnabled()) return false;
            int action = event.getActionMasked();
            if (action == MotionEvent.ACTION_DOWN) {
                pressedVisual = true;
                invalidate();
            } else if (action == MotionEvent.ACTION_UP || action == MotionEvent.ACTION_CANCEL) {
                pressedVisual = false;
                invalidate();
            }
            return super.onTouchEvent(event);
        }

        @Override
        protected void onDraw(Canvas canvas) {
            int w = getWidth();
            int h = getHeight();
            if (w <= 0 || h <= 0) return;

            boolean enabled = isEnabled();
            float padY = 2.5f * density;
            float top = padY;
            float bot = h - padY;
            float midY = h * 0.5f;
            float barH = bot - top;
            float bevel = Math.min(barH * 0.44f, 18f * density);
            float railHalfH = Math.max(2.2f * density, barH * 0.12f);

            float bodyL = showRails ? Math.min(w * 0.11f, 34f * density) : 2f * density;
            float bodyR = w - bodyL;
            if (bodyR - bodyL < bevel * 3f) {
                bodyL = 2f * density;
                bodyR = w - 2f * density;
            }

            // Build single continuous Snakes menu silhouette (wing rails + pointed hexagonal center)
            shapePath.reset();
            if (showRails) {
                shapePath.moveTo(0f, midY - railHalfH);
                shapePath.lineTo(bodyL, midY - railHalfH);
                shapePath.lineTo(bodyL + bevel, top);
                shapePath.lineTo(bodyR - bevel, top);
                shapePath.lineTo(bodyR, midY - railHalfH);
                shapePath.lineTo(w, midY - railHalfH);
                shapePath.lineTo(w, midY + railHalfH);
                shapePath.lineTo(bodyR, midY + railHalfH);
                shapePath.lineTo(bodyR - bevel, bot);
                shapePath.lineTo(bodyL + bevel, bot);
                shapePath.lineTo(bodyL, midY + railHalfH);
                shapePath.lineTo(0f, midY + railHalfH);
                shapePath.close();
            } else {
                shapePath.moveTo(bodyL, midY);
                shapePath.lineTo(bodyL + bevel, top);
                shapePath.lineTo(bodyR - bevel, top);
                shapePath.lineTo(bodyR, midY);
                shapePath.lineTo(bodyR - bevel, bot);
                shapePath.lineTo(bodyL + bevel, bot);
                shapePath.close();
            }

            int fillCol;
            int strokeCol;
            int txtCol;
            boolean drawGlow = false;

            if (!enabled) {
                fillCol = HEX_FILL_DISABLED;
                strokeCol = Color.rgb(34, 34, 96);
                txtCol = TEXT_DISABLED;
            } else {
                switch (style) {
                    case PRIMARY:
                        fillCol = pressedVisual ? Color.rgb(42, 38, 204) : Color.rgb(22, 18, 134);
                        strokeCol = pressedVisual ? TEXT_WHITE : HEX_GLOW_BRIGHT;
                        txtCol = pressedVisual ? TEXT_WHITE : Color.rgb(226, 232, 255);
                        drawGlow = true;
                        break;
                    case CYAN:
                        fillCol = pressedVisual ? Color.rgb(18, 64, 92) : Color.rgb(12, 28, 66);
                        strokeCol = pressedVisual ? Color.rgb(166, 246, 255) : ACCENT_CYAN;
                        txtCol = pressedVisual ? TEXT_WHITE : Color.rgb(154, 236, 248);
                        drawGlow = pressedVisual;
                        break;
                    case DANGER:
                        fillCol = pressedVisual ? Color.rgb(124, 18, 28) : Color.rgb(58, 10, 18);
                        strokeCol = pressedVisual ? Color.rgb(255, 168, 176) : ACCENT_CRIMSON_HI;
                        txtCol = pressedVisual ? TEXT_WHITE : Color.rgb(255, 146, 156);
                        drawGlow = pressedVisual;
                        break;
                    case SECONDARY:
                    default:
                        fillCol = pressedVisual ? HEX_FILL_PRESSED : HEX_FILL;
                        strokeCol = pressedVisual ? HEX_GLOW_BRIGHT : HEX_STROKE;
                        txtCol = pressedVisual ? TEXT_WHITE : TEXT_PERIWINKLE;
                        drawGlow = pressedVisual;
                        break;
                }
            }

            fillPaint.setColor(fillCol);
            canvas.drawPath(shapePath, fillPaint);

            if (drawGlow) {
                glowPaint.setColor(Color.argb(pressedVisual ? 120 : 72,
                        Color.red(strokeCol), Color.green(strokeCol), Color.blue(strokeCol)));
                glowPaint.setStrokeWidth(4.5f * density);
                canvas.drawPath(shapePath, glowPaint);
            }

            strokePaint.setColor(strokeCol);
            strokePaint.setStrokeWidth((style == Style.PRIMARY || pressedVisual ? 1.8f : 1.25f) * density);
            canvas.drawPath(shapePath, strokePaint);

            float baseTextPx = (style == Style.PRIMARY ? 15.5f : 14f) * density;
            textPaint.setTextSize(baseTextPx);
            float availTextW = Math.max(24f * density, (bodyR - bodyL) - bevel * 2f - 8f * density);
            float measuredW = textPaint.measureText(text);
            if (measuredW > availTextW) {
                textPaint.setTextSize(Math.max(10f * density, baseTextPx * (availTextW / measuredW)));
            }
            textPaint.setColor(txtCol);
            Paint.FontMetrics fm = textPaint.getFontMetrics();
            float textY = midY - (fm.ascent + fm.descent) * 0.5f;
            canvas.drawText(text, w * 0.5f, textY, textPaint);
        }
    }

    /**
     * Compact pointed-hexagon status badge (e.g., [READY], [REQUIRED]).
     */
    public static final class HexBadgeView extends View {
        private final Paint fillPaint = new Paint(Paint.ANTI_ALIAS_FLAG);
        private final Paint strokePaint = new Paint(Paint.ANTI_ALIAS_FLAG);
        private final Paint textPaint = new Paint(Paint.ANTI_ALIAS_FLAG);
        private final Path hexPath = new Path();
        private final float density;

        private String text = "";
        private int fillColor = HEX_FILL;
        private int strokeColor = ACCENT_GREEN;
        private int textColor = ACCENT_GREEN;

        public HexBadgeView(Context context) {
            super(context);
            this.density = context.getResources().getDisplayMetrics().density;
            fillPaint.setStyle(Paint.Style.FILL);
            strokePaint.setStyle(Paint.Style.STROKE);
            strokePaint.setStrokeWidth(1.3f * density);
            textPaint.setTypeface(Typeface.create(Typeface.SANS_SERIF, Typeface.BOLD));
            textPaint.setTextAlign(Paint.Align.CENTER);
            textPaint.setTextSize(10.5f * density);
            textPaint.setLetterSpacing(0.10f);
        }

        public void setBadge(String label, int fill, int stroke, int txt) {
            this.text = label;
            this.fillColor = fill;
            this.strokeColor = stroke;
            this.textColor = txt;
            requestLayout();
            invalidate();
        }

        @Override
        protected void onMeasure(int widthMeasureSpec, int heightMeasureSpec) {
            float tw = textPaint.measureText(text);
            int w = Math.round(tw + 26f * density);
            int h = Math.round(24f * density);
            setMeasuredDimension(resolveSize(w, widthMeasureSpec), resolveSize(h, heightMeasureSpec));
        }

        @Override
        protected void onDraw(Canvas canvas) {
            int w = getWidth();
            int h = getHeight();
            if (w <= 0 || h <= 0) return;
            float ins = 1.2f * density;
            float bevel = 7f * density;
            float midY = h * 0.5f;

            hexPath.reset();
            hexPath.moveTo(ins, midY);
            hexPath.lineTo(ins + bevel, ins);
            hexPath.lineTo(w - ins - bevel, ins);
            hexPath.lineTo(w - ins, midY);
            hexPath.lineTo(w - ins - bevel, h - ins);
            hexPath.lineTo(ins + bevel, h - ins);
            hexPath.close();

            fillPaint.setColor(fillColor);
            canvas.drawPath(hexPath, fillPaint);
            strokePaint.setColor(strokeColor);
            canvas.drawPath(hexPath, strokePaint);

            textPaint.setColor(textColor);
            Paint.FontMetrics fm = textPaint.getFontMetrics();
            canvas.drawText(text, w * 0.5f, midY - (fm.ascent + fm.descent) * 0.5f, textPaint);
        }
    }

    /**
     * Sleek Snakes-styled option toggle row with a sharp pointed-hexagon ON/OFF indicator.
     */
    public static final class ToggleRow extends LinearLayout {
        public interface OnToggleListener {
            void onToggled(boolean checked);
        }

        private boolean checked;
        private final HexBadgeView statePill;
        private final TextView titleView;

        public ToggleRow(Context context, String title, String subtitle, boolean initial, OnToggleListener listener) {
            super(context);
            this.checked = initial;
            setOrientation(HORIZONTAL);
            setGravity(Gravity.CENTER_VERTICAL);
            setPadding(dp(context, 4), dp(context, 7), dp(context, 4), dp(context, 7));
            setClickable(true);
            setFocusable(true);

            LinearLayout labels = new LinearLayout(context);
            labels.setOrientation(VERTICAL);
            LayoutParams lblLp = new LayoutParams(0, ViewGroup.LayoutParams.WRAP_CONTENT, 1f);
            lblLp.setMarginEnd(dp(context, 10));
            addView(labels, lblLp);

            titleView = new TextView(context);
            titleView.setText(title);
            titleView.setTextSize(13.5f);
            titleView.setTypeface(Typeface.DEFAULT_BOLD);
            labels.addView(titleView);

            if (subtitle != null && !subtitle.isEmpty()) {
                TextView subView = new TextView(context);
                subView.setText(subtitle);
                subView.setTextSize(11.5f);
                subView.setTextColor(TEXT_MUTED);
                labels.addView(subView);
            }

            statePill = new HexBadgeView(context);
            addView(statePill);
            syncVisual();

            setOnClickListener(v -> {
                checked = !checked;
                syncVisual();
                if (listener != null) listener.onToggled(checked);
            });
        }

        public void setChecked(boolean val) {
            this.checked = val;
            syncVisual();
        }

        private void syncVisual() {
            if (checked) {
                titleView.setTextColor(TEXT_WHITE);
                statePill.setBadge("ON", Color.rgb(24, 24, 146), HEX_GLOW_BRIGHT, TEXT_WHITE);
            } else {
                titleView.setTextColor(TEXT_MUTED);
                statePill.setBadge("OFF", Color.rgb(12, 12, 42), Color.rgb(52, 56, 118), TEXT_MUTED);
            }
        }
    }

    /**
     * Centered Snakes section title flanked by thin horizontal cobalt rail lines.
     */
    public static LinearLayout makeSectionHeader(Context ctx, String text) {
        LinearLayout row = new LinearLayout(ctx);
        row.setOrientation(LinearLayout.HORIZONTAL);
        row.setGravity(Gravity.CENTER_VERTICAL);
        LinearLayout.LayoutParams rlp = new LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT);
        rlp.topMargin = dp(ctx, 10);
        rlp.bottomMargin = dp(ctx, 8);
        row.setLayoutParams(rlp);

        View leftLine = new View(ctx);
        leftLine.setBackgroundColor(PANEL_BORDER);
        LinearLayout.LayoutParams llp = new LinearLayout.LayoutParams(0, dp(ctx, 1.5f), 1f);
        llp.setMarginEnd(dp(ctx, 10));
        row.addView(leftLine, llp);

        TextView tv = new TextView(ctx);
        tv.setText(text);
        tv.setTextColor(TEXT_WHITE);
        tv.setTextSize(14f);
        tv.setTypeface(Typeface.DEFAULT_BOLD);
        tv.setLetterSpacing(0.08f);
        row.addView(tv);

        View rightLine = new View(ctx);
        rightLine.setBackgroundColor(PANEL_BORDER);
        LinearLayout.LayoutParams rlp2 = new LinearLayout.LayoutParams(0, dp(ctx, 1.5f), 1f);
        rlp2.setMarginStart(dp(ctx, 10));
        row.addView(rightLine, rlp2);

        return row;
    }

    /**
     * Thin subtle horizontal cobalt divider between toggle rows.
     */
    public static View makeDivider(Context ctx) {
        View v = new View(ctx);
        v.setBackgroundColor(Color.argb(95, 58, 66, 168));
        LinearLayout.LayoutParams lp = new LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, Math.max(1, dp(ctx, 0.75f)));
        v.setLayoutParams(lp);
        return v;
    }

    /**
     * Custom Evolver-bar styled opacity slider (matching Snakes' blue Level-1 Evolver bar!).
     */
    public static final class EvolverSlider extends View {
        public interface OnValueListener {
            void onChanged(int value, boolean finalCommit);
        }

        private final Paint trackPaint = new Paint(Paint.ANTI_ALIAS_FLAG);
        private final Paint fillPaint  = new Paint(Paint.ANTI_ALIAS_FLAG);
        private final Paint gleamPaint = new Paint(Paint.ANTI_ALIAS_FLAG);
        private final Paint thumbPaint = new Paint(Paint.ANTI_ALIAS_FLAG);
        private final Paint strokePaint = new Paint(Paint.ANTI_ALIAS_FLAG);
        private final Path thumbPath = new Path();
        private final float density;

        private final int minVal;
        private final int maxVal;
        private int value;
        private OnValueListener listener;

        public EvolverSlider(Context ctx, int minVal, int maxVal, int initial, OnValueListener listener) {
            super(ctx);
            this.density = ctx.getResources().getDisplayMetrics().density;
            this.minVal = minVal;
            this.maxVal = maxVal;
            this.value = Math.max(minVal, Math.min(maxVal, initial));
            this.listener = listener;

            trackPaint.setStyle(Paint.Style.FILL);
            trackPaint.setColor(Color.rgb(12, 12, 46));
            fillPaint.setStyle(Paint.Style.FILL);
            fillPaint.setColor(EVOLVER_BLUE);
            gleamPaint.setStyle(Paint.Style.FILL);
            gleamPaint.setColor(EVOLVER_HI);
            thumbPaint.setStyle(Paint.Style.FILL);
            thumbPaint.setColor(HEX_FILL_PRESSED);
            strokePaint.setStyle(Paint.Style.STROKE);
            strokePaint.setStrokeWidth(1.4f * density);
        }

        @Override
        protected void onMeasure(int widthMeasureSpec, int heightMeasureSpec) {
            int w = MeasureSpec.getSize(widthMeasureSpec);
            int h = Math.round(32f * density);
            setMeasuredDimension(w, resolveSize(h, heightMeasureSpec));
        }

        private void updateFromX(float x, boolean commit) {
            float pad = 12f * density;
            float span = Math.max(1f, getWidth() - pad * 2f);
            float frac = Math.max(0f, Math.min(1f, (x - pad) / span));
            int nv = minVal + Math.round(frac * (maxVal - minVal));
            if (nv != value || commit) {
                value = nv;
                invalidate();
                if (listener != null) listener.onChanged(value, commit);
            }
        }

        @Override
        public boolean onTouchEvent(MotionEvent event) {
            int act = event.getActionMasked();
            if (act == MotionEvent.ACTION_DOWN || act == MotionEvent.ACTION_MOVE) {
                getParent().requestDisallowInterceptTouchEvent(true);
                updateFromX(event.getX(), false);
                return true;
            } else if (act == MotionEvent.ACTION_UP || act == MotionEvent.ACTION_CANCEL) {
                updateFromX(event.getX(), true);
                return true;
            }
            return super.onTouchEvent(event);
        }

        @Override
        protected void onDraw(Canvas canvas) {
            int w = getWidth();
            int h = getHeight();
            if (w <= 0 || h <= 0) return;

            float pad = 12f * density;
            float cy = h * 0.5f;
            float barH = 8f * density;
            float left = pad;
            float right = w - pad;
            float frac = (float) (value - minVal) / (float) Math.max(1, maxVal - minVal);
            float fillR = left + (right - left) * frac;

            // Track
            canvas.drawRect(left, cy - barH * 0.5f, right, cy + barH * 0.5f, trackPaint);

            // Royal blue Evolver fill + bright center gleam
            if (fillR > left) {
                canvas.drawRect(left, cy - barH * 0.5f, fillR, cy + barH * 0.5f, fillPaint);
                canvas.drawRect(left, cy - barH * 0.16f, fillR, cy + barH * 0.16f, gleamPaint);
            }

            // Track wireframe outline
            strokePaint.setColor(HEX_STROKE);
            canvas.drawRect(left, cy - barH * 0.5f, right, cy + barH * 0.5f, strokePaint);

            // Diamond/hex thumb
            float r = 9f * density;
            thumbPath.reset();
            thumbPath.moveTo(fillR, cy - r);
            thumbPath.lineTo(fillR + r * 0.85f, cy);
            thumbPath.lineTo(fillR, cy + r);
            thumbPath.lineTo(fillR - r * 0.85f, cy);
            thumbPath.close();
            canvas.drawPath(thumbPath, thumbPaint);
            strokePaint.setColor(HEX_GLOW_BRIGHT);
            canvas.drawPath(thumbPath, strokePaint);
        }
    }
}
