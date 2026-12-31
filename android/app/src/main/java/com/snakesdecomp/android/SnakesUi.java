package com.snakesdecomp.android;

import android.animation.ValueAnimator;
import android.content.Context;
import android.graphics.Bitmap;
import android.graphics.Canvas;
import android.graphics.Color;
import android.graphics.ColorFilter;
import android.graphics.LinearGradient;
import android.graphics.Paint;
import android.graphics.Path;
import android.graphics.PixelFormat;
import android.graphics.RadialGradient;
import android.graphics.Rect;
import android.graphics.RectF;
import android.graphics.Shader;
import android.graphics.Typeface;
import android.graphics.drawable.Drawable;
import android.os.SystemClock;
import android.util.TypedValue;
import android.view.Gravity;
import android.view.KeyEvent;
import android.view.MotionEvent;
import android.view.View;
import android.view.ViewGroup;
import android.view.animation.DecelerateInterpolator;
import android.widget.LinearLayout;
import android.widget.TextView;

/**
 * Refined UI kit modeled directly on Nokia N-Gage / Symbian S60 Snakes' real menu aesthetic:
 *   - Pure pitch-black backdrop with the user's own mainlogo.spt tiled dimly in motion
 *     (and a quiet dark-indigo wireframe fallback before game files are imported)
 *   - Disciplined cobalt-indigo (#140F6E) + crisp white/periwinkle palette
 *   - True edge-to-edge full-bleed pointed-hexagon menu bars with razor-thin active outline
 *   - Clean smooth animated pill switches and minimal Evolver-bar sliders
 */
public final class SnakesUi {

    public static final int BG_BLACK           = Color.rgb(0, 0, 0);
    public static final int PANEL_FILL         = Color.argb(232, 7, 8, 24);
    public static final int PANEL_BORDER       = Color.rgb(38, 43, 122);

    public static final int HEX_FILL           = Color.rgb(20, 15, 110);   // #140F6E (exact Snakes menu cobalt)
    public static final int HEX_FILL_ACTIVE    = Color.rgb(28, 21, 146);   // #1C1592
    public static final int HEX_FILL_PRESSED   = Color.rgb(42, 34, 186);   // #2A22BA
    public static final int HEX_FILL_DISABLED  = Color.rgb(12, 10, 56);
    public static final int HEX_OUTLINE_ACTIVE = Color.rgb(196, 204, 255); // #C4CCFF razor rim
    public static final int HEX_OUTLINE_SUBTLE = Color.rgb(46, 52, 146);

    public static final int TEXT_WHITE         = Color.rgb(244, 246, 255);
    public static final int TEXT_PERIWINKLE    = Color.rgb(174, 182, 238);
    public static final int TEXT_MUTED         = Color.rgb(112, 118, 168);
    public static final int TEXT_DISABLED      = Color.rgb(66, 70, 118);

    public static final int ACCENT_CRIMSON     = Color.rgb(220, 62, 78);
    public static final int ACCENT_GREEN       = Color.rgb(68, 214, 126);
    public static final int ACCENT_CYAN        = Color.rgb(74, 198, 224);
    public static final int EVOLVER_BLUE       = Color.rgb(38, 78, 224);
    public static final int EVOLVER_HI         = Color.rgb(118, 158, 255);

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
     * Authentic Snakes menu backdrop:
     *   - When the user's real mainlogo.spt bitmap is available, tiles it subtly at low opacity
     *     in a smooth diagonal scroll — mirroring the real game's menu background.
     *   - Before game files are imported, displays a quiet pitch-black + whisper-subtle deep
     *     indigo radial ambiance and low-contrast perspective horizon grid.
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
        private Shader ambientShader;

        public BackdropView(Context context) {
            super(context);
            this.density = context.getResources().getDisplayMetrics().density;
            bmpPaint.setAlpha(46); // Subtle, authentic low-contrast wallpaper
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
                ambientShader = new RadialGradient(
                        w * 0.5f, h * 0.24f, Math.max(w, h) * 0.65f,
                        new int[] { Color.argb(46, 26, 24, 128), Color.TRANSPARENT },
                        null, Shader.TileMode.CLAMP);
                vignetteShader = new LinearGradient(
                        0f, 0f, 0f, h,
                        new int[] {
                                Color.argb(145, 0, 0, 0),
                                Color.argb(30, 0, 0, 0),
                                Color.argb(50, 0, 0, 0),
                                Color.argb(175, 0, 0, 0)
                        },
                        new float[] { 0f, 0.22f, 0.78f, 1f },
                        Shader.TileMode.CLAMP);
            }

            long elapsed = SystemClock.uptimeMillis() - startMs;

            if (logoTile != null && !logoTile.isRecycled()) {
                // Authentic Snakes scrolling tiled logo wallpaper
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
                // Quiet, refined pre-import ambiance: subtle midnight-indigo glow + low-contrast floor
                shadePaint.setShader(ambientShader);
                canvas.drawRect(0f, 0f, w, h, shadePaint);

                float scroll = ((elapsed % 6000L) / 6000.0f);
                float horizonY = h * 0.56f;
                float floorH = h - horizonY;
                float cx = w * 0.5f;
                if (floorH > 20f) {
                    int numRows = 10;
                    for (int i = 0; i < numRows; i++) {
                        float depth = (i + (1.0f - scroll)) / (float) numRows;
                        if (depth <= 0.06f) continue;
                        float y = horizonY + floorH * (depth * depth);
                        int alpha = Math.min(48, Math.max(4, Math.round(depth * depth * 52f)));
                        gridPaint.setColor(Color.argb(alpha, 82, 92, 186));
                        canvas.drawLine(0f, y, w, y, gridPaint);
                    }
                    int halfCols = 7;
                    float spread = w * 0.15f;
                    for (int c = -halfCols; c <= halfCols; c++) {
                        float xTop = cx + c * (spread * 0.22f);
                        float xBot = cx + c * (spread * 1.95f);
                        int alpha = Math.max(8, 38 - Math.abs(c) * 4);
                        gridPaint.setColor(Color.argb(alpha, 76, 86, 178));
                        canvas.drawLine(xTop, horizonY, xBot, h, gridPaint);
                    }
                }
            }

            // Soft top/bottom vignette so the logo and menu bars sit cleanly
            shadePaint.setShader(vignetteShader);
            canvas.drawRect(0f, 0f, w, h, shadePaint);
            shadePaint.setShader(null);

            if (animActive) {
                postInvalidateDelayed(33L);
            }
        }
    }

    /**
     * Hero header view:
     *   - Displays the real mainlogo.spt sprite decoded from the user's game files when ready.
     *   - Before import, displays a clean, restrained geometric monogram + crisp typographic wordmark
     *     (zero fake-stroked Roboto or noisy arcs).
     */
    public static final class LogoHeaderView extends View {
        private final Paint bmpPaint = new Paint(Paint.ANTI_ALIAS_FLAG | Paint.FILTER_BITMAP_FLAG);
        private final Paint fillPaint = new Paint(Paint.ANTI_ALIAS_FLAG);
        private final Paint strokePaint = new Paint(Paint.ANTI_ALIAS_FLAG);
        private final Paint titlePaint = new Paint(Paint.ANTI_ALIAS_FLAG);
        private final Paint subPaint = new Paint(Paint.ANTI_ALIAS_FLAG);
        private final RectF dstRect = new RectF();
        private final Path glyphPath = new Path();
        private final float density;

        private Bitmap logoBitmap;

        public LogoHeaderView(Context context) {
            super(context);
            this.density = context.getResources().getDisplayMetrics().density;

            fillPaint.setStyle(Paint.Style.FILL);
            strokePaint.setStyle(Paint.Style.STROKE);

            titlePaint.setTypeface(boldTypeface());
            titlePaint.setTextAlign(Paint.Align.CENTER);
            titlePaint.setLetterSpacing(0.26f);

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
            int h = Math.round((logoBitmap != null ? 116f : 104f) * density);
            setMeasuredDimension(w, resolveSize(h, heightMeasureSpec));
        }

        @Override
        protected void onDraw(Canvas canvas) {
            int w = getWidth();
            int h = getHeight();
            if (w <= 0 || h <= 0) return;

            float cx = w * 0.5f;

            if (logoBitmap != null && !logoBitmap.isRecycled()) {
                // Draw authentic Snakes mainlogo.spt scaled cleanly with generous breathing room
                float maxW = Math.min(w * 0.72f, 268f * density);
                float maxH = h * 0.86f;
                float aspect = (float) logoBitmap.getWidth() / Math.max(1, logoBitmap.getHeight());
                float drawW = maxW;
                float drawH = drawW / aspect;
                if (drawH > maxH) {
                    drawH = maxH;
                    drawW = drawH * aspect;
                }
                float left = cx - drawW * 0.5f;
                float top = (h - drawH) * 0.5f;
                dstRect.set(left, top, left + drawW, top + drawH);
                canvas.drawBitmap(logoBitmap, null, dstRect, bmpPaint);
                return;
            }

            // Clean-room pre-import header: crisp geometric crimson-faceted chevron emblem + refined white wordmark
            float emblemCy = h * 0.28f;
            float r = 14f * density;
            glyphPath.reset();
            glyphPath.moveTo(cx - r * 1.45f, emblemCy + r * 0.45f);
            glyphPath.lineTo(cx - r * 0.35f, emblemCy - r * 0.65f);
            glyphPath.lineTo(cx + r * 0.45f, emblemCy + r * 0.15f);
            glyphPath.lineTo(cx + r * 1.45f, emblemCy - r * 0.55f);
            strokePaint.setStrokeWidth(3.2f * density);
            strokePaint.setStrokeCap(Paint.Cap.SQUARE);
            strokePaint.setStrokeJoin(Paint.Join.MITER);
            strokePaint.setColor(Color.rgb(208, 36, 48));
            canvas.drawPath(glyphPath, strokePaint);

            // Tiny bright green crystal dot ahead of the snake vector
            fillPaint.setColor(ACCENT_GREEN);
            float dx = cx + r * 2.05f;
            float dy = emblemCy - r * 0.68f;
            float dr = 3.2f * density;
            glyphPath.reset();
            glyphPath.moveTo(dx, dy - dr);
            glyphPath.lineTo(dx + dr, dy);
            glyphPath.lineTo(dx, dy + dr);
            glyphPath.lineTo(dx - dr, dy);
            glyphPath.close();
            canvas.drawPath(glyphPath, fillPaint);

            // Crisp modern wordmark
            titlePaint.setTextSize(28f * density);
            titlePaint.setColor(TEXT_WHITE);
            canvas.drawText("SNAKES", cx, h * 0.72f, titlePaint);

            // Quiet, understated subtitle
            subPaint.setTextSize(11.5f * density);
            subPaint.setColor(TEXT_MUTED);
            canvas.drawText("N-GAGE & SYMBIAN S60", cx, h * 0.93f, subPaint);
        }
    }

    /**
     * Clean dark-indigo panel with subtle chamfered corners and a single hairline border
     * (zero busy corner ticks or double borders).
     */
    public static final class ChamferedPanelDrawable extends Drawable {
        private final Paint fillPaint = new Paint(Paint.ANTI_ALIAS_FLAG);
        private final Paint strokePaint = new Paint(Paint.ANTI_ALIAS_FLAG);
        private final Path path = new Path();
        private final float chamferPx;
        private final float strokePx;

        public ChamferedPanelDrawable(Context ctx, int fillColor, int borderColor, float chamferDp) {
            this.chamferPx = dpf(ctx, chamferDp);
            this.strokePx = dpf(ctx, 1.0f);

            fillPaint.setStyle(Paint.Style.FILL);
            fillPaint.setColor(fillColor);

            strokePaint.setStyle(Paint.Style.STROKE);
            strokePaint.setColor(borderColor);
            strokePaint.setStrokeWidth(strokePx);
        }

        @Override
        public void draw(Canvas canvas) {
            Rect b = getBounds();
            if (b.isEmpty()) return;
            float ins = strokePx * 0.5f;
            float l = b.left + ins;
            float t = b.top + ins;
            float r = b.right - ins;
            float bot = b.bottom - ins;
            float c = Math.min(chamferPx, Math.min((r - l) * 0.18f, (bot - t) * 0.18f));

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
            if (strokePaint.getColor() != 0) {
                canvas.drawPath(path, strokePaint);
            }
        }

        @Override public void setAlpha(int alpha) { fillPaint.setAlpha(alpha); strokePaint.setAlpha(alpha); }
        @Override public void setColorFilter(ColorFilter cf) { fillPaint.setColorFilter(cf); strokePaint.setColorFilter(cf); }
        @Override public int getOpacity() { return PixelFormat.TRANSLUCENT; }
    }

    /**
     * Authentic Snakes pointed-hexagon menu bar modeled directly after CMenuItem::Draw():
     *   - Full-bleed mode (showRails = true): thin cobalt rails span 100% edge-to-edge across the screen,
     *     connecting cleanly into the centered pointed-hexagon body.
     *   - Unselected (SECONDARY): flat deep cobalt (#140F6E), NO noisy outline — clean & authentic!
     *   - Selected / Primary (PRIMARY) or pressed: subtle brighter cobalt + razor-sharp 1.3dp
     *     periwinkle-white outline along the entire silhouette + bright white text.
     */
    public static final class HexBarButton extends View {
        public enum Style {
            PRIMARY,    // Highlighted Snakes menu bar with razor-sharp periwinkle-white rim
            SECONDARY,  // Standard flat Snakes cobalt menu bar (clean, borderless until pressed)
            DANGER      // Standard cobalt bar with restrained crimson text for destructive actions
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
        private float maxBodyWidthDp = 310f;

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
            int minW = Math.round(96f * density);
            int w = resolveSize(minW, widthMeasureSpec);
            int h = resolveSize(desiredH, heightMeasureSpec);
            setMeasuredDimension(w, h);
        }

        @Override
        protected void onFocusChanged(boolean gainFocus, int direction, Rect previouslyFocusedRect) {
            super.onFocusChanged(gainFocus, direction, previouslyFocusedRect);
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
            float bevel = Math.min(barH * 0.44f, 19f * density);
            float railHalfH = Math.max(2.6f * density, barH * 0.125f);

            float bodyL;
            float bodyR;
            if (showRails) {
                float desiredBodyW = Math.min(w * 0.74f, maxBodyWidthDp * density);
                bodyL = Math.max(12f * density, (w - desiredBodyW) * 0.5f);
                bodyR = w - bodyL;
            } else {
                bodyL = 1.5f * density;
                bodyR = w - 1.5f * density;
            }

            shapePath.reset();
            if (showRails) {
                shapePath.moveTo(-2f * density, midY - railHalfH);
                shapePath.lineTo(bodyL, midY - railHalfH);
                shapePath.lineTo(bodyL + bevel, top);
                shapePath.lineTo(bodyR - bevel, top);
                shapePath.lineTo(bodyR, midY - railHalfH);
                shapePath.lineTo(w + 2f * density, midY - railHalfH);
                shapePath.lineTo(w + 2f * density, midY + railHalfH);
                shapePath.lineTo(bodyR, midY + railHalfH);
                shapePath.lineTo(bodyR - bevel, bot);
                shapePath.lineTo(bodyL + bevel, bot);
                shapePath.lineTo(bodyL, midY + railHalfH);
                shapePath.lineTo(-2f * density, midY + railHalfH);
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
            int strokeCol = 0;
            int txtCol;

            if (!enabled) {
                fillCol = HEX_FILL_DISABLED;
                txtCol = TEXT_DISABLED;
            } else if (style == Style.PRIMARY) {
                fillCol = (pressedVisual || focused) ? HEX_FILL_PRESSED : HEX_FILL_ACTIVE;
                strokeCol = focused ? ACCENT_CYAN : (pressedVisual ? TEXT_WHITE : HEX_OUTLINE_ACTIVE);
                txtCol = TEXT_WHITE;
            } else if (style == Style.DANGER) {
                fillCol = (pressedVisual || focused) ? Color.rgb(92, 16, 28) : Color.rgb(34, 12, 34);
                strokeCol = focused ? ACCENT_CYAN : (pressedVisual ? ACCENT_CRIMSON : Color.argb(120, 190, 56, 72));
                txtCol = (pressedVisual || focused) ? TEXT_WHITE : Color.rgb(236, 134, 146);
            } else {
                fillCol = (pressedVisual || focused) ? HEX_FILL_PRESSED : HEX_FILL;
                strokeCol = focused ? ACCENT_CYAN : (pressedVisual ? HEX_OUTLINE_ACTIVE : (showRails ? 0 : HEX_OUTLINE_SUBTLE));
                txtCol = (pressedVisual || focused) ? TEXT_WHITE : TEXT_PERIWINKLE;
            }

            fillPaint.setColor(fillCol);
            canvas.drawPath(shapePath, fillPaint);

            if (strokeCol != 0) {
                strokePaint.setColor(strokeCol);
                strokePaint.setStrokeWidth((focused ? 2.0f : (style == Style.PRIMARY || pressedVisual ? 1.4f : 1.0f)) * density);
                canvas.drawPath(shapePath, strokePaint);
            }

            float baseTextPx = (showRails ? 15.5f : 13.5f) * density;
            textPaint.setTextSize(baseTextPx);
            float availTextW = Math.max(24f * density, (bodyR - bodyL) - bevel * 2f - 8f * density);
            float measuredW = textPaint.measureText(text);
            if (measuredW > availTextW) {
                textPaint.setTextSize(Math.max(10.5f * density, baseTextPx * (availTextW / measuredW)));
            }
            textPaint.setColor(txtCol);
            Paint.FontMetrics fm = textPaint.getFontMetrics();
            float textY = midY - (fm.ascent + fm.descent) * 0.5f;
            canvas.drawText(text, w * 0.5f, textY, textPaint);
        }
    }

    /**
     * Smooth animated modern pill switch styled in Snakes' cobalt-periwinkle palette.
     */
    public static final class SnakesSwitch extends View {
        private final Paint trackPaint = new Paint(Paint.ANTI_ALIAS_FLAG);
        private final Paint borderPaint = new Paint(Paint.ANTI_ALIAS_FLAG);
        private final Paint thumbPaint = new Paint(Paint.ANTI_ALIAS_FLAG);
        private final RectF trackRect = new RectF();
        private final float density;

        private boolean checked;
        private float progress; // 0f = OFF, 1f = ON
        private ValueAnimator anim;

        public SnakesSwitch(Context context, boolean initial) {
            super(context);
            this.density = context.getResources().getDisplayMetrics().density;
            this.checked = initial;
            this.progress = initial ? 1f : 0f;
            trackPaint.setStyle(Paint.Style.FILL);
            borderPaint.setStyle(Paint.Style.STROKE);
            borderPaint.setStrokeWidth(1.1f * density);
            thumbPaint.setStyle(Paint.Style.FILL);
        }

        public void setChecked(boolean val, boolean animate) {
            if (this.checked == val && (!animate || Math.abs(progress - (val ? 1f : 0f)) < 0.01f)) {
                return;
            }
            this.checked = val;
            float target = val ? 1f : 0f;
            if (anim != null) anim.cancel();
            if (!animate) {
                progress = target;
                invalidate();
                return;
            }
            anim = ValueAnimator.ofFloat(progress, target);
            anim.setDuration(150L);
            anim.setInterpolator(new DecelerateInterpolator());
            anim.addUpdateListener(a -> {
                progress = (float) a.getAnimatedValue();
                invalidate();
            });
            anim.start();
        }

        @Override
        protected void onMeasure(int widthMeasureSpec, int heightMeasureSpec) {
            int w = Math.round(44f * density);
            int h = Math.round(24f * density);
            setMeasuredDimension(resolveSize(w, widthMeasureSpec), resolveSize(h, heightMeasureSpec));
        }

        @Override
        protected void onDraw(Canvas canvas) {
            int w = getWidth();
            int h = getHeight();
            if (w <= 0 || h <= 0) return;

            float ins = 1.0f * density;
            trackRect.set(ins, ins, w - ins, h - ins);
            float rad = (h - ins * 2f) * 0.5f;

            trackPaint.setColor(lerpColor(Color.rgb(18, 20, 52), Color.rgb(34, 28, 168), progress));
            canvas.drawRoundRect(trackRect, rad, rad, trackPaint);

            borderPaint.setColor(lerpColor(Color.rgb(54, 58, 118), HEX_OUTLINE_ACTIVE, progress));
            canvas.drawRoundRect(trackRect, rad, rad, borderPaint);

            float thumbR = rad - 3.2f * density;
            float leftCx = ins + rad;
            float rightCx = w - ins - rad;
            float cx = leftCx + (rightCx - leftCx) * progress;
            float cy = h * 0.5f;

            thumbPaint.setColor(lerpColor(Color.rgb(132, 138, 192), TEXT_WHITE, progress));
            canvas.drawCircle(cx, cy, thumbR, thumbPaint);
        }

        private static int lerpColor(int a, int b, float t) {
            int r = Math.round(Color.red(a) + (Color.red(b) - Color.red(a)) * t);
            int g = Math.round(Color.green(a) + (Color.green(b) - Color.green(a)) * t);
            int bl = Math.round(Color.blue(a) + (Color.blue(b) - Color.blue(a)) * t);
            return Color.rgb(r, g, bl);
        }
    }

    /**
     * Clean, spacious option row with smooth animated SnakesSwitch.
     */
    public static final class ToggleRow extends LinearLayout {
        public interface OnToggleListener {
            void onToggled(boolean checked);
        }

        private boolean checked;
        private final SnakesSwitch switchView;
        private final TextView titleView;

        public ToggleRow(Context context, String title, String subtitle, boolean initial, OnToggleListener listener) {
            super(context);
            this.checked = initial;
            setOrientation(HORIZONTAL);
            setGravity(Gravity.CENTER_VERTICAL);
            setPadding(dp(context, 4), dp(context, 10), dp(context, 4), dp(context, 10));
            setClickable(true);
            setFocusable(true);

            LinearLayout labels = new LinearLayout(context);
            labels.setOrientation(VERTICAL);
            LayoutParams lblLp = new LayoutParams(0, ViewGroup.LayoutParams.WRAP_CONTENT, 1f);
            lblLp.setMarginEnd(dp(context, 14));
            addView(labels, lblLp);

            titleView = new TextView(context);
            titleView.setText(title);
            titleView.setTextSize(14.5f);
            titleView.setTypeface(mediumTypeface());
            labels.addView(titleView);

            if (subtitle != null && !subtitle.isEmpty()) {
                TextView subView = new TextView(context);
                subView.setText(subtitle);
                subView.setTextSize(12f);
                subView.setTextColor(TEXT_MUTED);
                subView.setPadding(0, dp(context, 1.5f), 0, 0);
                labels.addView(subView);
            }

            switchView = new SnakesSwitch(context, initial);
            addView(switchView);
            syncVisual(false);

            setOnClickListener(v -> {
                checked = !checked;
                syncVisual(true);
                if (listener != null) listener.onToggled(checked);
            });
        }

        public void setChecked(boolean val) {
            this.checked = val;
            syncVisual(false);
        }

        @Override
        protected void onFocusChanged(boolean gainFocus, int direction, Rect previouslyFocusedRect) {
            super.onFocusChanged(gainFocus, direction, previouslyFocusedRect);
            if (gainFocus) {
                setBackground(new ChamferedPanelDrawable(
                        getContext(), Color.argb(110, 32, 46, 150), ACCENT_CYAN, 6f));
            } else {
                setBackground(null);
            }
        }

        @Override
        public boolean onKeyUp(int keyCode, KeyEvent event) {
            if (keyCode == KeyEvent.KEYCODE_BUTTON_A
                    || keyCode == KeyEvent.KEYCODE_DPAD_CENTER
                    || keyCode == KeyEvent.KEYCODE_ENTER) {
                performClick();
                return true;
            }
            return super.onKeyUp(keyCode, event);
        }

        private void syncVisual(boolean animate) {
            titleView.setTextColor(checked ? TEXT_WHITE : TEXT_PERIWINKLE);
            switchView.setChecked(checked, animate);
        }
    }

    /**
     * Clean centered screen title matching Snakes' real menu headings (e.g., "Options", "Single Player").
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

    /**
     * Hairline divider between rows.
     */
    public static View makeDivider(Context ctx) {
        View v = new View(ctx);
        v.setBackgroundColor(Color.argb(72, 74, 84, 186));
        LinearLayout.LayoutParams lp = new LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, Math.max(1, dp(ctx, 0.75f)));
        v.setLayoutParams(lp);
        return v;
    }

    /**
     * Quiet uppercase-spaced section label for settings panels.
     */
    public static TextView makeSectionLabel(Context ctx, String text, int topPadDp, int bottomPadDp) {
        TextView tv = new TextView(ctx);
        tv.setText(text);
        tv.setTextColor(TEXT_PERIWINKLE);
        tv.setTextSize(12f);
        tv.setTypeface(boldTypeface());
        tv.setLetterSpacing(0.08f);
        tv.setPadding(dp(ctx, 4), dp(ctx, topPadDp), dp(ctx, 4), dp(ctx, bottomPadDp));
        return tv;
    }

    /**
     * Minimal Evolver-bar styled opacity/tuning slider with D-pad/gamepad support.
     */
    public static final class EvolverSlider extends View {
        public interface OnValueListener {
            void onChanged(int value, boolean finalCommit);
        }

        private final Paint trackPaint = new Paint(Paint.ANTI_ALIAS_FLAG);
        private final Paint fillPaint  = new Paint(Paint.ANTI_ALIAS_FLAG);
        private final Paint thumbPaint = new Paint(Paint.ANTI_ALIAS_FLAG);
        private final Paint strokePaint = new Paint(Paint.ANTI_ALIAS_FLAG);
        private final RectF trackRect = new RectF();
        private final RectF fillRect  = new RectF();
        private final float density;

        private final int minVal;
        private final int maxVal;
        private int value;
        private final OnValueListener listener;

        public EvolverSlider(Context ctx, int minVal, int maxVal, int initial, OnValueListener listener) {
            super(ctx);
            this.density = ctx.getResources().getDisplayMetrics().density;
            this.minVal = minVal;
            this.maxVal = maxVal;
            this.value = Math.max(minVal, Math.min(maxVal, initial));
            this.listener = listener;
            setFocusable(true);

            trackPaint.setStyle(Paint.Style.FILL);
            trackPaint.setColor(Color.rgb(16, 18, 52));

            fillPaint.setStyle(Paint.Style.FILL);
            fillPaint.setColor(EVOLVER_BLUE);

            thumbPaint.setStyle(Paint.Style.FILL);
            thumbPaint.setColor(TEXT_WHITE);

            strokePaint.setStyle(Paint.Style.STROKE);
            strokePaint.setStrokeWidth(1.0f * density);
            strokePaint.setColor(Color.rgb(66, 74, 166));
        }

        public void setValue(int val) {
            int clamped = Math.max(minVal, Math.min(maxVal, val));
            if (clamped != this.value) {
                this.value = clamped;
                invalidate();
            }
        }

        @Override
        protected void onFocusChanged(boolean gainFocus, int direction, Rect previouslyFocusedRect) {
            super.onFocusChanged(gainFocus, direction, previouslyFocusedRect);
            invalidate();
        }

        @Override
        public boolean onKeyDown(int keyCode, KeyEvent event) {
            if (keyCode == KeyEvent.KEYCODE_DPAD_LEFT || keyCode == KeyEvent.KEYCODE_DPAD_RIGHT) {
                int step = Math.max(1, (maxVal - minVal) / 14);
                int delta = (keyCode == KeyEvent.KEYCODE_DPAD_RIGHT) ? step : -step;
                int nv = Math.max(minVal, Math.min(maxVal, value + delta));
                if (nv != value) {
                    value = nv;
                    invalidate();
                    if (listener != null) listener.onChanged(value, true);
                }
                return true;
            }
            return super.onKeyDown(keyCode, event);
        }

        @Override
        protected void onMeasure(int widthMeasureSpec, int heightMeasureSpec) {
            int w = MeasureSpec.getSize(widthMeasureSpec);
            int h = Math.round(34f * density);
            setMeasuredDimension(resolveSize(w, widthMeasureSpec), resolveSize(h, heightMeasureSpec));
        }

        private void updateFromX(float x, boolean commit) {
            float pad = 12f * density;
            float usable = Math.max(1f, getWidth() - pad * 2f);
            float frac = Math.max(0f, Math.min(1f, (x - pad) / usable));
            int nv = minVal + Math.round(frac * (maxVal - minVal));
            if (nv != value || commit) {
                value = nv;
                invalidate();
                if (listener != null) listener.onChanged(value, commit);
            }
        }

        @Override
        public boolean onTouchEvent(MotionEvent event) {
            switch (event.getActionMasked()) {
                case MotionEvent.ACTION_DOWN:
                    getParent().requestDisallowInterceptTouchEvent(true);
                    updateFromX(event.getX(), false);
                    return true;
                case MotionEvent.ACTION_MOVE:
                    updateFromX(event.getX(), false);
                    return true;
                case MotionEvent.ACTION_UP:
                case MotionEvent.ACTION_CANCEL:
                    updateFromX(event.getX(), true);
                    getParent().requestDisallowInterceptTouchEvent(false);
                    return true;
                default:
                    return super.onTouchEvent(event);
            }
        }

        @Override
        protected void onDraw(Canvas canvas) {
            int w = getWidth();
            int h = getHeight();
            if (w <= 0 || h <= 0) return;

            float pad = 12f * density;
            float midY = h * 0.5f;
            float trackH = 6f * density;
            float r = trackH * 0.5f;
            float left = pad;
            float right = w - pad;
            float frac = (float) (value - minVal) / Math.max(1, maxVal - minVal);
            float thumbX = left + (right - left) * frac;

            trackRect.set(left, midY - r, right, midY + r);
            canvas.drawRoundRect(trackRect, r, r, trackPaint);
            strokePaint.setColor(isFocused() ? ACCENT_CYAN : Color.rgb(66, 74, 166));
            strokePaint.setStrokeWidth((isFocused() ? 1.6f : 1.0f) * density);
            canvas.drawRoundRect(trackRect, r, r, strokePaint);

            if (thumbX > left + 1f) {
                fillRect.set(left, midY - r, thumbX, midY + r);
                canvas.drawRoundRect(fillRect, r, r, fillPaint);
            }

            if (isFocused()) {
                canvas.drawCircle(thumbX, midY, 10.5f * density, strokePaint);
            }
            canvas.drawCircle(thumbX, midY, 8f * density, thumbPaint);
        }
    }
}
