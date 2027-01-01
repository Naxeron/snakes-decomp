package com.snakesdecomp.android;

import android.content.Context;
import android.graphics.Bitmap;
import android.graphics.Canvas;
import android.graphics.Color;
import android.graphics.LinearGradient;
import android.graphics.Paint;
import android.graphics.Path;
import android.graphics.RadialGradient;
import android.graphics.Rect;
import android.graphics.RectF;
import android.graphics.Shader;
import android.graphics.Typeface;
import android.os.SystemClock;
import android.util.TypedValue;
import android.view.Gravity;
import android.view.KeyEvent;
import android.view.MotionEvent;
import android.view.View;
import android.view.ViewGroup;
import android.widget.LinearLayout;
import android.widget.TextView;

/**
 * 1:1 clean-room UI kit modeled directly on Nokia N-Gage / Symbian S60 Snakes' real
 * CRenderer3D & CMenuItem visual specification (src/decomp/camera3d.c & ui_menu_mgr.c):
 *   - Exact RGB444 palette: #110066 bar fill (0x0106), #AAAAFF pulsing rim & active text (0x0AAF),
 *     #666699 unselected text (0x0669), #444466 disabled text (0x0446), #771111/#FFBBBB crimson.
 *   - Exact CMenuItem geometry: pointed wings (0.30 * h) & continuous edge-to-edge rails (0.20 * h).
 *   - Authentic pulsing highlight wave (50%..100% brightness) on active selection.
 *   - Snakes-styled segmented progress bar for file import operations.
 */
public final class SnakesUi {

    // Exact Snakes CRenderer3D light profile A (camera3d.c:21-26)
    public static final int BG_BLACK           = Color.rgb(0, 0, 0);
    public static final int HEX_FILL           = Color.rgb(17, 0, 102);    // #110066 (exact 0x0106)
    public static final int HEX_FILL_ACTIVE    = Color.rgb(21, 5, 118);
    public static final int HEX_FILL_PRESSED   = Color.rgb(112, 104, 178); // lerp_rgb444_white flash
    public static final int HEX_FILL_DISABLED  = Color.rgb(10, 0, 56);

    public static final int HEX_OUTLINE_ACTIVE = Color.rgb(170, 170, 255); // #AAAAFF (exact 0x0AAF)
    public static final int HEX_OUTLINE_SUBTLE = Color.rgb(68, 68, 136);   // #444488

    public static final int TEXT_WHITE         = Color.rgb(255, 255, 255); // #FFFFFF (exact 0x0FFF)
    public static final int TEXT_SELECTED      = Color.rgb(170, 170, 255); // #AAAAFF (exact 0x0AAF)
    public static final int TEXT_PERIWINKLE    = Color.rgb(102, 102, 153); // #666699 (exact 0x0669)
    public static final int TEXT_MUTED         = Color.rgb(116, 120, 178);
    public static final int TEXT_DISABLED      = Color.rgb(68, 68, 102);   // #444466 (exact 0x0446)

    // Exact Snakes CRenderer3D light profile B (camera3d.c:29-34) & crystal accents
    public static final int CRIMSON_FILL       = Color.rgb(119, 17, 17);   // #771111 (exact 0x0711)
    public static final int CRIMSON_RIM        = Color.rgb(255, 187, 187); // #FFBBBB (exact 0x0FBB)
    public static final int ACCENT_CRIMSON     = Color.rgb(255, 119, 119); // #FF7777 (0x0F77)
    public static final int ACCENT_GREEN       = Color.rgb(102, 255, 170); // #66FFAA (0x06FA)
    public static final int ACCENT_CYAN        = Color.rgb(102, 224, 255);

    private static Typeface sMediumTypeface;
    private static Typeface sBoldTypeface;

    private SnakesUi() {}

    public static Typeface mediumTypeface() {
        if (sMediumTypeface == null) {
            sMediumTypeface = Typeface.create("sans-serif-medium", Typeface.NORMAL);
        }
        return sMediumTypeface;
    }

    public static Typeface boldTypeface() {
        if (sBoldTypeface == null) {
            sBoldTypeface = Typeface.create("sans-serif", Typeface.BOLD);
        }
        return sBoldTypeface;
    }

    public static int dp(Context ctx, float v) {
        return Math.round(TypedValue.applyDimension(
                TypedValue.COMPLEX_UNIT_DIP, v, ctx.getResources().getDisplayMetrics()));
    }

    public static float dpf(Context ctx, float v) {
        return TypedValue.applyDimension(
                TypedValue.COMPLEX_UNIT_DIP, v, ctx.getResources().getDisplayMetrics());
    }

    /**
     * Exact Snakes pulse brightness multiplier matching CMenuItem::Update (0x800..0x1000 wave).
     */
    public static float menuPulseFactor(long nowMs) {
        float phase = (nowMs % 1400L) / 1400.0f;
        float tri = (phase < 0.5f) ? (phase * 2.0f) : (2.0f - phase * 2.0f);
        return 0.52f + 0.48f * tri;
    }

    public static int scaleRgb(int color, float factor) {
        int r = Math.min(255, Math.max(0, Math.round(Color.red(color) * factor)));
        int g = Math.min(255, Math.max(0, Math.round(Color.green(color) * factor)));
        int b = Math.min(255, Math.max(0, Math.round(Color.blue(color) * factor)));
        return Color.argb(Color.alpha(color), r, g, b);
    }

    /**
     * Builds an exact CMenuItem pointed-hexagon path with optional edge-to-edge horizontal rails.
     * Proportions match ui_menu_mgr.c: bevel = 0.30 * h (6/20), railHalfH = 0.10 * h (2/20).
     */
    public static void buildMenuHexPath(Path out, float left, float top, float right, float bottom,
                                        boolean withRails, float fullW, float density) {
        float h = bottom - top;
        float midY = (top + bottom) * 0.5f;
        float bevel = Math.min(h * 0.30f, (right - left) * 0.28f);
        float railHalfH = Math.max(1.8f * density, h * 0.10f);

        out.reset();
        if (withRails) {
            float bleed = 2.0f * density;
            out.moveTo(-bleed, midY - railHalfH);
            out.lineTo(left, midY - railHalfH);
            out.lineTo(left + bevel, top);
            out.lineTo(right - bevel, top);
            out.lineTo(right, midY - railHalfH);
            out.lineTo(fullW + bleed, midY - railHalfH);
            out.lineTo(fullW + bleed, midY + railHalfH);
            out.lineTo(right, midY + railHalfH);
            out.lineTo(right - bevel, bottom);
            out.lineTo(left + bevel, bottom);
            out.lineTo(left, midY + railHalfH);
            out.lineTo(-bleed, midY + railHalfH);
            out.close();
        } else {
            out.moveTo(left, midY);
            out.lineTo(left + bevel, top);
            out.lineTo(right - bevel, top);
            out.lineTo(right, midY);
            out.lineTo(right - bevel, bottom);
            out.lineTo(left + bevel, bottom);
            out.close();
        }
    }

    /**
     * Authentic Snakes pitch-black menu backdrop:
     *   - Before game files are imported: pure black with a crisp, understated 3D Snakes
     *     perspective arena grid gliding slowly beneath the horizon.
     *   - If the user's real mainlogo.spt bitmap is available, tiles it subtly in diagonal motion.
     */
    public static final class BackdropView extends View {
        private final Paint bmpPaint = new Paint(Paint.ANTI_ALIAS_FLAG | Paint.FILTER_BITMAP_FLAG);
        private final Paint gridPaint = new Paint(Paint.ANTI_ALIAS_FLAG);
        private final Paint shadePaint = new Paint();
        private final RectF dstRect = new RectF();
        private final float density;

        private Bitmap logoTile;
        private boolean animActive = false;
        private final long startMs = SystemClock.uptimeMillis();
        private int lastW = -1, lastH = -1;
        private Shader vignetteShader;
        private Shader horizonGlow;

        public BackdropView(Context context) {
            super(context);
            this.density = context.getResources().getDisplayMetrics().density;
            bmpPaint.setAlpha(44);
            gridPaint.setStyle(Paint.Style.STROKE);
            gridPaint.setStrokeWidth(0.9f * density);
        }

        public void setLogoBitmap(Bitmap bmp) {
            this.logoTile = bmp;
            invalidate();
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

            if (lastW != w || lastH != h) {
                lastW = w;
                lastH = h;
                horizonGlow = new RadialGradient(
                        w * 0.5f, h * 0.54f, Math.max(w, h) * 0.55f,
                        new int[] { Color.argb(36, 28, 12, 148), Color.TRANSPARENT },
                        null, Shader.TileMode.CLAMP);
                vignetteShader = new LinearGradient(
                        0f, 0f, 0f, h,
                        new int[] {
                                Color.argb(150, 0, 0, 0),
                                Color.argb(12, 0, 0, 0),
                                Color.argb(24, 0, 0, 0),
                                Color.argb(170, 0, 0, 0)
                        },
                        new float[] { 0f, 0.24f, 0.80f, 1f },
                        Shader.TileMode.CLAMP);
            }

            long elapsed = SystemClock.uptimeMillis() - startMs;

            if (logoTile != null && !logoTile.isRecycled()) {
                float tileW = Math.min(w * 0.52f, 220f * density);
                float tileH = tileW * ((float) logoTile.getHeight() / Math.max(1, logoTile.getWidth()));
                float stepX = tileW * 1.18f;
                float stepY = tileH * 1.55f;

                float phaseX = ((elapsed % 16000L) / 16000.0f) * stepX;
                float phaseY = ((elapsed % 22000L) / 22000.0f) * stepY;

                int rowIdx = 0;
                for (float y = -stepY + phaseY; y < h + stepY; y += stepY, rowIdx++) {
                    float rowShift = (rowIdx & 1) == 0 ? 0f : (stepX * 0.5f);
                    for (float x = -stepX * 2f + phaseX + rowShift; x < w + stepX; x += stepX) {
                        dstRect.set(x, y, x + tileW, y + tileH);
                        canvas.drawBitmap(logoTile, null, dstRect, bmpPaint);
                    }
                }
            } else {
                shadePaint.setShader(horizonGlow);
                canvas.drawRect(0f, 0f, w, h, shadePaint);

                float scroll = (elapsed % 5600L) / 5600.0f;
                float horizonY = h * 0.56f;
                float floorH = h - horizonY;
                float cx = w * 0.5f;
                if (floorH > 20f) {
                    int numRows = 11;
                    for (int i = 0; i < numRows; i++) {
                        float depth = (i + (1.0f - scroll)) / (float) numRows;
                        if (depth <= 0.05f) continue;
                        float y = horizonY + floorH * (depth * depth);
                        int alpha = Math.min(54, Math.max(4, Math.round(depth * depth * 58f)));
                        gridPaint.setColor(Color.argb(alpha, 102, 102, 186));
                        canvas.drawLine(0f, y, w, y, gridPaint);
                    }
                    int halfCols = 7;
                    float spread = w * 0.15f;
                    for (int c = -halfCols; c <= halfCols; c++) {
                        float xTop = cx + c * (spread * 0.22f);
                        float xBot = cx + c * (spread * 1.95f);
                        int alpha = Math.max(8, 42 - Math.abs(c) * 4);
                        gridPaint.setColor(Color.argb(alpha, 96, 96, 178));
                        canvas.drawLine(xTop, horizonY, xBot, h, gridPaint);
                    }
                }
            }

            shadePaint.setShader(vignetteShader);
            canvas.drawRect(0f, 0f, w, h, shadePaint);
            shadePaint.setShader(null);

            if (animActive) {
                postInvalidateDelayed(33L);
            }
        }
    }

    /**
     * Clean-room Snakes title header:
     *   - Uses real mainlogo.spt if decoded from the user's game files.
     *   - Before import, renders a clean 3D faceted isometric crimson snake + emerald crystal
     *     mark above crisp Snakes-style white typography.
     */
    public static final class LogoHeaderView extends View {
        private final Paint bmpPaint = new Paint(Paint.ANTI_ALIAS_FLAG | Paint.FILTER_BITMAP_FLAG);
        private final Paint fillPaint = new Paint(Paint.ANTI_ALIAS_FLAG);
        private final Paint strokePaint = new Paint(Paint.ANTI_ALIAS_FLAG);
        private final Paint titlePaint = new Paint(Paint.ANTI_ALIAS_FLAG);
        private final Paint subPaint = new Paint(Paint.ANTI_ALIAS_FLAG);
        private final RectF dstRect = new RectF();
        private final Path polyPath = new Path();
        private final float density;

        private Bitmap logoBitmap;

        public LogoHeaderView(Context context) {
            super(context);
            this.density = context.getResources().getDisplayMetrics().density;

            fillPaint.setStyle(Paint.Style.FILL);
            strokePaint.setStyle(Paint.Style.STROKE);
            strokePaint.setStrokeJoin(Paint.Join.MITER);

            titlePaint.setTypeface(boldTypeface());
            titlePaint.setTextAlign(Paint.Align.CENTER);
            titlePaint.setLetterSpacing(0.24f);

            subPaint.setTypeface(mediumTypeface());
            subPaint.setTextAlign(Paint.Align.CENTER);
            subPaint.setLetterSpacing(0.14f);
        }

        public void setLogoBitmap(Bitmap bmp) {
            this.logoBitmap = bmp;
            requestLayout();
            invalidate();
        }

        @Override
        protected void onMeasure(int widthMeasureSpec, int heightMeasureSpec) {
            int w = MeasureSpec.getSize(widthMeasureSpec);
            int h = Math.round((logoBitmap != null ? 114f : 122f) * density);
            setMeasuredDimension(w, resolveSize(h, heightMeasureSpec));
        }

        private void drawIsoBlock(Canvas canvas, float cx, float cy, float rx, float ry, float depth,
                                  int topCol, int leftCol, int rightCol, int edgeCol) {
            // Left face
            polyPath.reset();
            polyPath.moveTo(cx - rx, cy);
            polyPath.lineTo(cx, cy + ry);
            polyPath.lineTo(cx, cy + ry + depth);
            polyPath.lineTo(cx - rx, cy + depth);
            polyPath.close();
            fillPaint.setColor(leftCol);
            canvas.drawPath(polyPath, fillPaint);

            // Right face
            polyPath.reset();
            polyPath.moveTo(cx + rx, cy);
            polyPath.lineTo(cx, cy + ry);
            polyPath.lineTo(cx, cy + ry + depth);
            polyPath.lineTo(cx + rx, cy + depth);
            polyPath.close();
            fillPaint.setColor(rightCol);
            canvas.drawPath(polyPath, fillPaint);

            // Top diamond face
            polyPath.reset();
            polyPath.moveTo(cx, cy - ry);
            polyPath.lineTo(cx + rx, cy);
            polyPath.lineTo(cx, cy + ry);
            polyPath.lineTo(cx - rx, cy);
            polyPath.close();
            fillPaint.setColor(topCol);
            canvas.drawPath(polyPath, fillPaint);

            strokePaint.setStrokeWidth(0.95f * density);
            strokePaint.setColor(edgeCol);
            canvas.drawPath(polyPath, strokePaint);
        }

        @Override
        protected void onDraw(Canvas canvas) {
            int w = getWidth();
            int h = getHeight();
            if (w <= 0 || h <= 0) return;

            float cx = w * 0.5f;

            if (logoBitmap != null && !logoBitmap.isRecycled()) {
                float maxW = Math.min(w * 0.72f, 268f * density);
                float maxH = h * 0.86f;
                float aspect = (float) logoBitmap.getWidth() / Math.max(1, logoBitmap.getHeight());
                float drawW = maxW;
                float drawH = drawW / aspect;
                if (drawH > maxH) {
                    drawH = maxH;
                    drawW = drawH * aspect;
                }
                dstRect.set(cx - drawW * 0.5f, (h - drawH) * 0.5f,
                        cx + drawW * 0.5f, (h + drawH) * 0.5f);
                canvas.drawBitmap(logoBitmap, null, dstRect, bmpPaint);
                return;
            }

            // Clean-room 3D isometric crimson polygonal snake segments + emerald crystal pickup
            float rx = 7.4f * density;
            float ry = 4.4f * density;
            float depth = 5.4f * density;
            float baseY = h * 0.34f;
            int topRed   = Color.rgb(236, 31, 50);
            int leftRed  = Color.rgb(168, 15, 30);
            int rightRed = Color.rgb(120, 10, 22);
            int hiEdge   = Color.rgb(255, 214, 220);

            // Tail -> body zig-zag -> head (back-to-front painter's order)
            drawIsoBlock(canvas, cx - rx * 2.1f, baseY + ry * 0.1f, rx, ry, depth, topRed, leftRed, rightRed, hiEdge);
            drawIsoBlock(canvas, cx - rx * 1.0f, baseY + ry * 1.15f, rx, ry, depth, topRed, leftRed, rightRed, hiEdge);
            drawIsoBlock(canvas, cx + rx * 0.1f, baseY + ry * 0.1f, rx, ry, depth, topRed, leftRed, rightRed, hiEdge);
            drawIsoBlock(canvas, cx + rx * 1.2f, baseY - ry * 0.95f, rx, ry, depth,
                    Color.rgb(255, 56, 74), Color.rgb(186, 18, 36), rightRed, TEXT_WHITE);

            // Glowing emerald octahedron crystal ahead of the snake
            float gx = cx + rx * 2.85f;
            float gy = baseY - ry * 1.85f;
            float gr = 5.4f * density;
            polyPath.reset();
            polyPath.moveTo(gx, gy - gr * 1.25f);
            polyPath.lineTo(gx + gr * 0.95f, gy);
            polyPath.lineTo(gx, gy + gr * 1.15f);
            polyPath.lineTo(gx - gr * 0.95f, gy);
            polyPath.close();
            fillPaint.setColor(ACCENT_GREEN);
            canvas.drawPath(polyPath, fillPaint);
            strokePaint.setStrokeWidth(0.95f * density);
            strokePaint.setColor(Color.rgb(230, 255, 240));
            canvas.drawPath(polyPath, strokePaint);

            // Crisp Snakes white wordmark
            titlePaint.setTextSize(28f * density);
            titlePaint.setColor(TEXT_WHITE);
            canvas.drawText("SNAKES", cx, h * 0.74f, titlePaint);

            subPaint.setTextSize(11.5f * density);
            subPaint.setColor(TEXT_SELECTED);
            canvas.drawText("N-GAGE  /  SYMBIAN S60", cx, h * 0.94f, subPaint);
        }
    }

    /**
     * Exact 1:1 Snakes pointed-hexagon CMenuItem bar with edge-to-edge rails and real pulsing highlight.
     */
    public static final class HexBarButton extends View {
        public enum Style {
            PRIMARY,    // Selected Snakes menu item: #110066 fill + pulsing #AAAAFF outline & text
            SECONDARY,  // Unselected Snakes menu item: #110066 fill + #666699 text (no border until pressed)
            DANGER      // Profile-B crimson menu bar (#771111 fill + #FFBBBB rim)
        }

        private final Paint fillPaint = new Paint(Paint.ANTI_ALIAS_FLAG);
        private final Paint strokePaint = new Paint(Paint.ANTI_ALIAS_FLAG);
        private final Paint textPaint = new Paint(Paint.ANTI_ALIAS_FLAG);
        private final Path shapePath = new Path();
        private final float density;

        private String text = "";
        private Style style = Style.SECONDARY;
        private boolean showRails = true;
        private boolean pressedVisual = false;
        private float barHeightDp = 46f;
        private float maxBodyWidthDp = 304f;
        private boolean pulseRunning = false;

        public HexBarButton(Context context, String label, Style style) {
            super(context);
            this.density = context.getResources().getDisplayMetrics().density;
            this.text = label;
            this.style = style;

            fillPaint.setStyle(Paint.Style.FILL);
            strokePaint.setStyle(Paint.Style.STROKE);
            strokePaint.setStrokeJoin(Paint.Join.MITER);

            textPaint.setTypeface(boldTypeface());
            textPaint.setTextAlign(Paint.Align.CENTER);
            textPaint.setLetterSpacing(0.02f);

            setClickable(true);
            setFocusable(true);
        }

        public void setText(String label) {
            this.text = label != null ? label : "";
            invalidate();
        }

        public void setStyle(Style style) {
            this.style = style;
            syncPulse();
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

        private boolean shouldPulse() {
            return isEnabled() && isAttachedToWindow() && getVisibility() == VISIBLE
                    && (style == Style.PRIMARY || isFocused());
        }

        private void syncPulse() {
            pulseRunning = shouldPulse();
            if (pulseRunning) {
                postInvalidateOnAnimation();
            }
        }

        @Override
        protected void onAttachedToWindow() {
            super.onAttachedToWindow();
            syncPulse();
        }

        @Override
        protected void onDetachedFromWindow() {
            pulseRunning = false;
            super.onDetachedFromWindow();
        }

        @Override
        public void setEnabled(boolean enabled) {
            super.setEnabled(enabled);
            syncPulse();
            invalidate();
        }

        @Override
        protected void onMeasure(int widthMeasureSpec, int heightMeasureSpec) {
            int desiredH = Math.round(barHeightDp * density);
            int minW = Math.round(96f * density);
            int w = resolveSize(minW, widthMeasureSpec);
            int h = resolveSize(desiredH, heightMeasureSpec);
            setMeasuredDimension(w, h);
        }

        @Override
        protected void onFocusChanged(boolean gainFocus, int direction, Rect previouslyFocusedRect) {
            super.onFocusChanged(gainFocus, direction, previouslyFocusedRect);
            syncPulse();
            invalidate();
        }

        @Override
        public boolean onKeyDown(int keyCode, KeyEvent event) {
            if (isEnabled() && (keyCode == KeyEvent.KEYCODE_BUTTON_A
                    || keyCode == KeyEvent.KEYCODE_DPAD_CENTER
                    || keyCode == KeyEvent.KEYCODE_ENTER)) {
                pressedVisual = true;
                invalidate();
                return true;
            }
            return super.onKeyDown(keyCode, event);
        }

        @Override
        public boolean onKeyUp(int keyCode, KeyEvent event) {
            if (isEnabled() && (keyCode == KeyEvent.KEYCODE_BUTTON_A
                    || keyCode == KeyEvent.KEYCODE_DPAD_CENTER
                    || keyCode == KeyEvent.KEYCODE_ENTER)) {
                pressedVisual = false;
                invalidate();
                performClick();
                return true;
            }
            return super.onKeyUp(keyCode, event);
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
            boolean focused = enabled && isFocused();
            float padY = 2.0f * density;
            float top = padY;
            float bot = h - padY;
            float midY = h * 0.5f;
            float barH = bot - top;
            float bevel = barH * 0.30f;

            float bodyL;
            float bodyR;
            if (showRails) {
                float desiredBodyW = Math.min(w * 0.78f, maxBodyWidthDp * density);
                bodyL = Math.max(14f * density, (w - desiredBodyW) * 0.5f);
                bodyR = w - bodyL;
            } else {
                bodyL = 1.5f * density;
                bodyR = w - 1.5f * density;
            }

            buildMenuHexPath(shapePath, bodyL, top, bodyR, bot, showRails, w, density);

            float pulse = menuPulseFactor(SystemClock.uptimeMillis());
            int fillCol;
            int strokeCol = 0;
            int txtCol;

            if (!enabled) {
                fillCol = HEX_FILL_DISABLED;
                txtCol = TEXT_DISABLED;
            } else if (style == Style.DANGER) {
                fillCol = pressedVisual ? Color.rgb(164, 70, 70) : CRIMSON_FILL;
                strokeCol = (pressedVisual || focused)
                        ? TEXT_WHITE
                        : scaleRgb(CRIMSON_RIM, 0.75f);
                txtCol = pressedVisual ? TEXT_WHITE : CRIMSON_RIM;
            } else if (style == Style.PRIMARY || focused) {
                fillCol = pressedVisual ? HEX_FILL_PRESSED : HEX_FILL;
                strokeCol = pressedVisual ? TEXT_WHITE : scaleRgb(HEX_OUTLINE_ACTIVE, pulse);
                txtCol = pressedVisual ? TEXT_WHITE : TEXT_SELECTED;
            } else {
                fillCol = pressedVisual ? HEX_FILL_PRESSED : HEX_FILL;
                strokeCol = pressedVisual ? HEX_OUTLINE_ACTIVE : (showRails ? 0 : HEX_OUTLINE_SUBTLE);
                txtCol = pressedVisual ? TEXT_WHITE : TEXT_PERIWINKLE;
            }

            fillPaint.setColor(fillCol);
            canvas.drawPath(shapePath, fillPaint);

            if (strokeCol != 0) {
                strokePaint.setColor(strokeCol);
                strokePaint.setStrokeWidth((pressedVisual ? 1.7f : 1.3f) * density);
                canvas.drawPath(shapePath, strokePaint);
            }

            float baseTextPx = (showRails ? 15.5f : 13.5f) * density;
            textPaint.setTextSize(baseTextPx);
            float availTextW = Math.max(24f * density, (bodyR - bodyL) - bevel * 2f - 10f * density);
            float measuredW = textPaint.measureText(text);
            if (measuredW > availTextW) {
                textPaint.setTextSize(Math.max(10.5f * density, baseTextPx * (availTextW / measuredW)));
            }
            textPaint.setColor(txtCol);
            Paint.FontMetrics fm = textPaint.getFontMetrics();
            float textY = midY - (fm.ascent + fm.descent) * 0.5f;
            canvas.drawText(text, w * 0.5f, textY, textPaint);

            if (pulseRunning && shouldPulse()) {
                postInvalidateDelayed(33L);
            }
        }
    }

    /**
     * Authentic Snakes segmented progress bar modeled on CSliderWidget / CProgressBarWidget
     * (pointed-hexagon cobalt bar with scanning blue-to-lavender segments).
     */
    public static final class SegmentedProgressView extends View {
        private final Paint fillPaint = new Paint(Paint.ANTI_ALIAS_FLAG);
        private final Paint strokePaint = new Paint(Paint.ANTI_ALIAS_FLAG);
        private final Path barPath = new Path();
        private final float density;

        public SegmentedProgressView(Context context) {
            super(context);
            this.density = context.getResources().getDisplayMetrics().density;
            fillPaint.setStyle(Paint.Style.FILL);
            strokePaint.setStyle(Paint.Style.STROKE);
            strokePaint.setStrokeWidth(1.1f * density);
            strokePaint.setColor(HEX_OUTLINE_ACTIVE);
        }

        @Override
        protected void onMeasure(int widthMeasureSpec, int heightMeasureSpec) {
            int w = MeasureSpec.getSize(widthMeasureSpec);
            int h = Math.round(24f * density);
            setMeasuredDimension(resolveSize(w, widthMeasureSpec), resolveSize(h, heightMeasureSpec));
        }

        @Override
        protected void onDraw(Canvas canvas) {
            int w = getWidth();
            int h = getHeight();
            if (w <= 0 || h <= 0) return;

            float bodyW = Math.min(w * 0.72f, 260f * density);
            float bodyL = (w - bodyW) * 0.5f;
            float bodyR = w - bodyL;
            float top = 3f * density;
            float bot = h - 3f * density;

            buildMenuHexPath(barPath, bodyL, top, bodyR, bot, true, w, density);
            fillPaint.setColor(HEX_FILL);
            canvas.drawPath(barPath, fillPaint);
            canvas.drawPath(barPath, strokePaint);

            // Scanning Snakes segments inside the bar
            int segs = 12;
            float bevel = (bot - top) * 0.30f;
            float innerL = bodyL + bevel + 4f * density;
            float innerR = bodyR - bevel - 4f * density;
            float innerW = Math.max(10f, innerR - innerL);
            float gap = 3f * density;
            float segW = (innerW - gap * (segs - 1)) / segs;
            float phase = ((SystemClock.uptimeMillis() % 1100L) / 1100.0f) * segs;

            for (int i = 0; i < segs; i++) {
                float dist = Math.abs(i - phase);
                if (dist > segs * 0.5f) dist = segs - dist;
                float lit = Math.max(0f, 1.0f - dist / 2.6f);
                int r = Math.round(34 + lit * 216);
                int g = Math.round(34 + lit * 218);
                int b = Math.round(136 + lit * 119);
                fillPaint.setColor(Color.rgb(r, g, b));
                float sx = innerL + i * (segW + gap);
                canvas.drawRect(sx, top + 3.5f * density, sx + segW, bot - 3.5f * density, fillPaint);
            }

            if (getVisibility() == VISIBLE && isAttachedToWindow()) {
                postInvalidateDelayed(33L);
            }
        }
    }

    /**
     * Clean centered white heading matching Snakes' CLabelWidget titles.
     */
    public static TextView makePageTitle(Context ctx, String text) {
        TextView tv = new TextView(ctx);
        tv.setText(text);
        tv.setGravity(Gravity.CENTER);
        tv.setTextColor(TEXT_WHITE);
        tv.setTextSize(20f);
        tv.setTypeface(boldTypeface());
        tv.setLetterSpacing(0.02f);
        LinearLayout.LayoutParams lp = new LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT);
        lp.topMargin = dp(ctx, 14);
        lp.bottomMargin = dp(ctx, 14);
        tv.setLayoutParams(lp);
        return tv;
    }
}
