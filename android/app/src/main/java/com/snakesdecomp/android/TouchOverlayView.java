package com.snakesdecomp.android;

import android.content.Context;
import android.graphics.Canvas;
import android.graphics.Color;
import android.graphics.LinearGradient;
import android.graphics.Paint;
import android.graphics.Path;
import android.graphics.RectF;
import android.graphics.Shader;
import android.util.SparseArray;
import android.view.HapticFeedbackConstants;
import android.view.MotionEvent;
import android.view.View;

import java.util.ArrayList;
import java.util.HashMap;
import java.util.List;
import java.util.Map;

/**
 * Adaptive multi-touch controller overlay styled to match Nokia N-Gage Snakes:
 *   - Portrait: pure black wireframe perspective-grid deck directly under the 4:5 HD viewport
 *   - Landscape: translucent floating hexagonal wireframe controls over full-screen widescreen 3D
 *   - Pointed-hexagon Snakes menu bars for L OPT / SET / R PAUSE, chamfered wireframe D-pad,
 *     and glowing 6-sided hexagonal action buttons (BOOST 5, OK, ACT 7).
 */
public final class TouchOverlayView extends View {

    public interface Listener {
        void onViewportChanged(int x, int y, int w, int h);
        void onOpenSettings();
    }

    private enum ControlId {
        DPAD,
        BTN_BOOST,
        BTN_OK,
        BTN_ACT,
        BTN_SOFT_L,
        BTN_SOFT_R,
        BTN_SETTINGS
    }

    private static final class ButtonSpec {
        final ControlId id;
        final String label;
        final String sublabel;
        final int scanCode;
        final int keyCode;
        final boolean isHexAction;
        final RectF rect = new RectF();
        float cx, cy, radius;
        int accentColor;
        int fillTintColor;

        ButtonSpec(ControlId id, String label, String sublabel, int scan, int key,
                   boolean isHexAction, int accent, int fillTint) {
            this.id = id;
            this.label = label;
            this.sublabel = sublabel;
            this.scanCode = scan;
            this.keyCode = key;
            this.isHexAction = isHexAction;
            this.accentColor = accent;
            this.fillTintColor = fillTint;
        }

        boolean hitTest(float x, float y, float slop) {
            if (isHexAction) {
                float dx = x - cx;
                float dy = y - cy;
                float r = radius + slop;
                return (dx * dx + dy * dy) <= (r * r);
            }
            return x >= rect.left - slop && x <= rect.right + slop
                    && y >= rect.top - slop && y <= rect.bottom + slop;
        }
    }

    private static final class PointerTrack {
        ControlId target;
        int activeScan;
        int activeKey;
    }

    private final Listener listener;
    private final float density;

    private boolean controlsVisible = true;
    private int landscapeOpacityPct = 72;
    private boolean hapticsEnabled = true;

    private int insetLeft = 0, insetTop = 0, insetRight = 0, insetBottom = 0;
    private boolean isPortrait = false;
    private float deckTopY = 0f;

    // D-pad geometry
    private float dpadCx = 0f, dpadCy = 0f, dpadR = 0f;
    private int activeDpadScan = 0;

    // Cached viewport rect sent to native
    private int lastVpX = -1, lastVpY = -1, lastVpW = -1, lastVpH = -1;

    private final List<ButtonSpec> buttons = new ArrayList<>();
    private final ButtonSpec btnBoost;
    private final ButtonSpec btnOk;
    private final ButtonSpec btnAct;
    private final ButtonSpec btnSoftL;
    private final ButtonSpec btnSoftR;
    private final ButtonSpec btnSettings;

    private final SparseArray<PointerTrack> pointers = new SparseArray<>();
    private final Map<Integer, Integer> keyRefCounts = new HashMap<>();

    // Paints & reusable paths
    private final Paint deckBgPaint = new Paint();
    private final Paint deckGridPaint = new Paint(Paint.ANTI_ALIAS_FLAG);
    private final Paint deckRailPaint = new Paint(Paint.ANTI_ALIAS_FLAG);
    private final Paint deckFadePaint = new Paint();
    private final Paint fillPaint = new Paint(Paint.ANTI_ALIAS_FLAG);
    private final Paint strokePaint = new Paint(Paint.ANTI_ALIAS_FLAG);
    private final Paint glowPaint = new Paint(Paint.ANTI_ALIAS_FLAG);
    private final Paint textPaint = new Paint(Paint.ANTI_ALIAS_FLAG);
    private final Paint subTextPaint = new Paint(Paint.ANTI_ALIAS_FLAG);
    private final Paint arrowPaint = new Paint(Paint.ANTI_ALIAS_FLAG);
    private final Path shapePath = new Path();
    private final Path innerPath = new Path();
    private final Path arrowPath = new Path();

    private float lastDeckShaderTop = -1f;
    private int lastDeckShaderH = -1;

    public TouchOverlayView(Context context, Listener listener) {
        super(context);
        this.listener = listener;
        this.density = context.getResources().getDisplayMetrics().density;

        btnBoost = new ButtonSpec(ControlId.BTN_BOOST, "BOOST", "5",
                SnakesNative.SCAN_BOOST, SnakesNative.KEY_BOOST, true,
                SnakesUi.ACCENT_GREEN, Color.rgb(12, 42, 34));
        btnOk = new ButtonSpec(ControlId.BTN_OK, "OK", null,
                SnakesNative.SCAN_SELECT, SnakesNative.KEY_SELECT, true,
                SnakesUi.HEX_GLOW, SnakesUi.HEX_FILL);
        btnAct = new ButtonSpec(ControlId.BTN_ACT, "ACT", "7",
                SnakesNative.SCAN_SECONDARY, SnakesNative.KEY_SECONDARY, true,
                SnakesUi.ACCENT_CYAN, Color.rgb(10, 34, 56));
        btnSoftL = new ButtonSpec(ControlId.BTN_SOFT_L, "L OPT", null,
                SnakesNative.SCAN_SOFT_L, SnakesNative.KEY_SOFT_L, false,
                SnakesUi.HEX_GLOW, SnakesUi.HEX_FILL);
        btnSoftR = new ButtonSpec(ControlId.BTN_SOFT_R, "R PAUSE", null,
                SnakesNative.SCAN_SOFT_R, SnakesNative.KEY_SOFT_R, false,
                SnakesUi.HEX_GLOW, SnakesUi.HEX_FILL);
        btnSettings = new ButtonSpec(ControlId.BTN_SETTINGS, "SET", null,
                0, 0, false,
                SnakesUi.ACCENT_CYAN, Color.rgb(14, 24, 68));

        buttons.add(btnBoost);
        buttons.add(btnOk);
        buttons.add(btnAct);
        buttons.add(btnSoftL);
        buttons.add(btnSoftR);
        buttons.add(btnSettings);

        deckBgPaint.setStyle(Paint.Style.FILL);
        deckBgPaint.setColor(SnakesUi.BG_BLACK);

        deckGridPaint.setStyle(Paint.Style.STROKE);
        deckGridPaint.setStrokeWidth(dp(1.0f));

        deckRailPaint.setStyle(Paint.Style.FILL);

        fillPaint.setStyle(Paint.Style.FILL);
        strokePaint.setStyle(Paint.Style.STROKE);
        strokePaint.setStrokeJoin(Paint.Join.MITER);
        glowPaint.setStyle(Paint.Style.STROKE);
        glowPaint.setStrokeJoin(Paint.Join.MITER);

        textPaint.setTextAlign(Paint.Align.CENTER);
        textPaint.setFakeBoldText(true);
        textPaint.setLetterSpacing(0.06f);

        subTextPaint.setTextAlign(Paint.Align.CENTER);
        subTextPaint.setFakeBoldText(true);

        arrowPaint.setStyle(Paint.Style.FILL);

        setWillNotDraw(false);
        setClickable(false);
        setFocusable(false);
    }

    private float dp(float v) {
        return v * density;
    }

    public void applyPrefs(boolean visible, int opacityPct, boolean haptics) {
        boolean changed = (this.controlsVisible != visible)
                || (this.landscapeOpacityPct != opacityPct)
                || (this.hapticsEnabled != haptics);
        this.controlsVisible = visible;
        this.landscapeOpacityPct = Math.max(30, Math.min(100, opacityPct));
        this.hapticsEnabled = haptics;
        if (!visible) {
            releaseAllTrackedKeys();
        }
        if (changed) {
            recomputeLayout(getWidth(), getHeight());
            invalidate();
        }
    }

    public void setSafeInsets(int left, int top, int right, int bottom) {
        if (insetLeft == left && insetTop == top && insetRight == right && insetBottom == bottom) {
            return;
        }
        insetLeft = left;
        insetTop = top;
        insetRight = right;
        insetBottom = bottom;
        recomputeLayout(getWidth(), getHeight());
        invalidate();
    }

    public void releaseAllTrackedKeys() {
        pointers.clear();
        activeDpadScan = 0;
        if (!keyRefCounts.isEmpty()) {
            keyRefCounts.clear();
            SnakesNative.nativeReleaseAllKeys();
        }
        invalidate();
    }

    @Override
    protected void onSizeChanged(int w, int h, int oldw, int oldh) {
        super.onSizeChanged(w, h, oldw, oldh);
        releaseAllTrackedKeys();
        recomputeLayout(w, h);
    }

    private void recomputeLayout(int w, int h) {
        if (w <= 0 || h <= 0) return;

        isPortrait = (h > w);

        int vpX = 0, vpY = 0, vpW = 0, vpH = 0;

        if (isPortrait) {
            if (controlsVisible) {
                float availTop = insetTop + dp(6);
                float usableH = h - availTop - insetBottom;
                float deckH = Math.max(dp(248), Math.min(dp(336), usableH * 0.43f));
                float minGameH = Math.min(w * (208f / 176f) * 0.72f, usableH * 0.50f);
                if (usableH - deckH < minGameH) {
                    deckH = Math.max(dp(210), usableH - minGameH);
                }

                deckTopY = h - insetBottom - deckH;
                float gameAvailW = Math.max(1f, w - insetLeft - insetRight);
                float gameAvailH = Math.max(1f, deckTopY - availTop - dp(6));

                float origAspect = 176f / 208f;
                float gw, gh;
                if (gameAvailW / gameAvailH >= origAspect) {
                    gh = gameAvailH;
                    gw = gh * origAspect;
                } else {
                    gw = gameAvailW;
                    gh = gw / origAspect;
                }
                vpW = Math.max(1, Math.round(gw));
                vpH = Math.max(1, Math.round(gh));
                vpX = Math.round(insetLeft + (gameAvailW - vpW) * 0.5f);
                vpY = Math.round(availTop + (gameAvailH - vpH) * 0.5f);

                // Layout Snakes wireframe deck below deckTopY
                float padX = Math.max(dp(14), Math.max(insetLeft, insetRight) + dp(8));
                float pillH = dp(32);
                float pillY = deckTopY + dp(13);
                float softW = Math.min(dp(106), (w - padX * 2f) * 0.31f);
                float setW = dp(64);

                btnSoftL.rect.set(padX, pillY, padX + softW, pillY + pillH);
                btnSoftR.rect.set(w - padX - softW, pillY, w - padX, pillY + pillH);
                btnSettings.rect.set((w - setW) * 0.5f, pillY, (w + setW) * 0.5f, pillY + pillH);

                float mainTop = pillY + pillH + dp(10);
                float mainBottom = h - insetBottom - dp(12);
                float mainCy = (mainTop + mainBottom) * 0.5f;
                float mainAvailH = Math.max(dp(130), mainBottom - mainTop);

                dpadR = Math.min(dp(74), Math.min(mainAvailH * 0.45f, w * 0.21f));
                dpadCx = padX + dpadR + dp(6);
                dpadCy = mainCy;

                float boostR = Math.min(dp(39), dpadR * 0.55f);
                float okR    = Math.min(dp(30), dpadR * 0.43f);
                float actR   = Math.min(dp(28), dpadR * 0.40f);

                float rightAnchorX = w - padX - boostR - dp(6);
                btnBoost.cx = rightAnchorX;
                btnBoost.cy = mainCy + boostR * 0.36f;
                btnBoost.radius = boostR;

                btnOk.cx = rightAnchorX - boostR * 1.62f;
                btnOk.cy = mainCy - okR * 0.36f;
                btnOk.radius = okR;

                btnAct.cx = rightAnchorX - boostR * 0.08f;
                btnAct.cy = mainCy - boostR * 1.48f;
                btnAct.radius = actR;
            } else {
                deckTopY = h;
                dpadR = 0f;
                float setW = dp(58);
                float setH = dp(28);
                float right = w - insetRight - dp(12);
                float top = insetTop + dp(10);
                btnSettings.rect.set(right - setW, top, right, top + setH);
            }
        } else {
            // Landscape: full-screen edge-to-edge widescreen 3D viewport!
            deckTopY = h;
            float leftEdge = insetLeft + dp(18);
            float rightEdge = w - insetRight - dp(18);
            float topEdge = insetTop + dp(12);
            float bottomEdge = h - insetBottom - dp(16);

            if (controlsVisible) {
                float pillH = dp(30);
                float softW = dp(96);
                float setW = dp(58);

                btnSoftL.rect.set(leftEdge, topEdge, leftEdge + softW, topEdge + pillH);
                btnSettings.rect.set(leftEdge + softW + dp(10), topEdge,
                        leftEdge + softW + dp(10) + setW, topEdge + pillH);
                btnSoftR.rect.set(rightEdge - softW, topEdge, rightEdge, topEdge + pillH);

                dpadR = Math.min(dp(68), Math.min(h * 0.22f, w * 0.11f));
                dpadCx = leftEdge + dpadR + dp(4);
                dpadCy = bottomEdge - dpadR - dp(4);

                float boostR = Math.min(dp(37), dpadR * 0.55f);
                float okR    = Math.min(dp(28), dpadR * 0.42f);
                float actR   = Math.min(dp(26), dpadR * 0.39f);

                btnBoost.cx = rightEdge - boostR - dp(4);
                btnBoost.cy = bottomEdge - boostR - dp(4);
                btnBoost.radius = boostR;

                btnOk.cx = btnBoost.cx - boostR * 1.65f;
                btnOk.cy = btnBoost.cy - boostR * 0.30f;
                btnOk.radius = okR;

                btnAct.cx = btnBoost.cx - boostR * 0.15f;
                btnAct.cy = btnBoost.cy - boostR * 1.78f;
                btnAct.radius = actR;
            } else {
                dpadR = 0f;
                float setW = dp(58);
                float setH = dp(28);
                btnSettings.rect.set(rightEdge - setW, topEdge, rightEdge, topEdge + setH);
            }
        }

        if (vpX != lastVpX || vpY != lastVpY || vpW != lastVpW || vpH != lastVpH) {
            lastVpX = vpX;
            lastVpY = vpY;
            lastVpW = vpW;
            lastVpH = vpH;
            if (listener != null) {
                listener.onViewportChanged(vpX, vpY, vpW, vpH);
            }
        }
    }

    private void pressKey(int scan, int key) {
        if (scan == 0) return;
        int count = keyRefCounts.containsKey(scan) ? keyRefCounts.get(scan) : 0;
        keyRefCounts.put(scan, count + 1);
        if (count == 0) {
            SnakesNative.nativeSendKey(scan, key, true);
            if (hapticsEnabled) {
                performHapticFeedback(HapticFeedbackConstants.VIRTUAL_KEY);
            }
        }
    }

    private void releaseKey(int scan, int key) {
        if (scan == 0) return;
        Integer cur = keyRefCounts.get(scan);
        if (cur == null) return;
        if (cur <= 1) {
            keyRefCounts.remove(scan);
            SnakesNative.nativeSendKey(scan, key, false);
        } else {
            keyRefCounts.put(scan, cur - 1);
        }
    }

    private boolean isKeyHeld(int scan) {
        Integer cur = keyRefCounts.get(scan);
        return cur != null && cur > 0;
    }

    private int computeDpadDir(float x, float y, int[] outKey) {
        float dx = x - dpadCx;
        float dy = y - dpadCy;
        float distSq = dx * dx + dy * dy;
        float dead = dpadR * 0.22f;
        if (distSq < dead * dead) {
            outKey[0] = 0;
            return 0;
        }
        if (Math.abs(dx) >= Math.abs(dy)) {
            if (dx < 0) {
                outKey[0] = SnakesNative.KEY_LEFT;
                return SnakesNative.SCAN_LEFT;
            } else {
                outKey[0] = SnakesNative.KEY_RIGHT;
                return SnakesNative.SCAN_RIGHT;
            }
        } else {
            if (dy < 0) {
                outKey[0] = SnakesNative.KEY_UP;
                return SnakesNative.SCAN_UP;
            } else {
                outKey[0] = SnakesNative.KEY_DOWN;
                return SnakesNative.SCAN_DOWN;
            }
        }
    }

    private boolean hitDpad(float x, float y) {
        if (dpadR <= 0f) return false;
        float dx = x - dpadCx;
        float dy = y - dpadCy;
        float r = dpadR * 1.18f;
        return (dx * dx + dy * dy) <= (r * r);
    }

    private void refreshActiveDpadVisual() {
        int dir = 0;
        for (int i = 0; i < pointers.size(); i++) {
            PointerTrack tr = pointers.valueAt(i);
            if (tr.target == ControlId.DPAD && tr.activeScan != 0) {
                dir = tr.activeScan;
                break;
            }
        }
        activeDpadScan = dir;
    }

    @Override
    public boolean onTouchEvent(MotionEvent event) {
        int action = event.getActionMasked();
        int idx = event.getActionIndex();
        int pid = event.getPointerId(idx);

        switch (action) {
            case MotionEvent.ACTION_DOWN:
            case MotionEvent.ACTION_POINTER_DOWN: {
                float x = event.getX(idx);
                float y = event.getY(idx);

                if (btnSettings.hitTest(x, y, dp(8))) {
                    PointerTrack tr = new PointerTrack();
                    tr.target = ControlId.BTN_SETTINGS;
                    pointers.put(pid, tr);
                    invalidate();
                    return true;
                }

                if (!controlsVisible) {
                    return false;
                }

                if (hitDpad(x, y)) {
                    PointerTrack tr = new PointerTrack();
                    tr.target = ControlId.DPAD;
                    int[] keyOut = new int[1];
                    int scan = computeDpadDir(x, y, keyOut);
                    tr.activeScan = scan;
                    tr.activeKey = keyOut[0];
                    pointers.put(pid, tr);
                    if (scan != 0) pressKey(scan, keyOut[0]);
                    refreshActiveDpadVisual();
                    invalidate();
                    return true;
                }

                float slop = dp(10);
                for (ButtonSpec b : buttons) {
                    if (b.id == ControlId.BTN_SETTINGS) continue;
                    if (b.hitTest(x, y, slop)) {
                        PointerTrack tr = new PointerTrack();
                        tr.target = b.id;
                        tr.activeScan = b.scanCode;
                        tr.activeKey = b.keyCode;
                        pointers.put(pid, tr);
                        pressKey(b.scanCode, b.keyCode);
                        invalidate();
                        return true;
                    }
                }

                return isPortrait && y >= deckTopY;
            }

            case MotionEvent.ACTION_MOVE: {
                boolean dirty = false;
                int count = event.getPointerCount();
                for (int i = 0; i < count; i++) {
                    int id = event.getPointerId(i);
                    PointerTrack tr = pointers.get(id);
                    if (tr != null && tr.target == ControlId.DPAD) {
                        int[] keyOut = new int[1];
                        int newScan = computeDpadDir(event.getX(i), event.getY(i), keyOut);
                        if (newScan != tr.activeScan) {
                            if (tr.activeScan != 0) releaseKey(tr.activeScan, tr.activeKey);
                            tr.activeScan = newScan;
                            tr.activeKey = keyOut[0];
                            if (newScan != 0) pressKey(newScan, keyOut[0]);
                            dirty = true;
                        }
                    }
                }
                if (dirty) {
                    refreshActiveDpadVisual();
                    invalidate();
                }
                return pointers.size() > 0;
            }

            case MotionEvent.ACTION_UP:
            case MotionEvent.ACTION_POINTER_UP: {
                PointerTrack tr = pointers.get(pid);
                if (tr != null) {
                    pointers.remove(pid);
                    if (tr.target == ControlId.BTN_SETTINGS) {
                        if (btnSettings.hitTest(event.getX(idx), event.getY(idx), dp(14))) {
                            if (hapticsEnabled) {
                                performHapticFeedback(HapticFeedbackConstants.VIRTUAL_KEY);
                            }
                            if (listener != null) listener.onOpenSettings();
                        }
                    } else if (tr.activeScan != 0) {
                        releaseKey(tr.activeScan, tr.activeKey);
                    }
                    refreshActiveDpadVisual();
                    invalidate();
                    return true;
                }
                return false;
            }

            case MotionEvent.ACTION_CANCEL: {
                releaseAllTrackedKeys();
                return true;
            }

            default:
                return false;
        }
    }

    private int alphaScaled(int baseAlpha, boolean solidDeck) {
        if (solidDeck) return baseAlpha;
        return Math.max(0, Math.min(255, (baseAlpha * landscapeOpacityPct) / 100));
    }

    private void buildHexPath(Path out, float cx, float cy, float r) {
        out.reset();
        for (int i = 0; i < 6; i++) {
            double ang = Math.toRadians(60.0 * i); // flat-top / pointed-sides hexagon matching Snakes!
            float px = cx + (float) (Math.cos(ang) * r);
            float py = cy + (float) (Math.sin(ang) * r);
            if (i == 0) out.moveTo(px, py);
            else out.lineTo(px, py);
        }
        out.close();
    }

    private void buildOctagonPath(Path out, float cx, float cy, float r) {
        out.reset();
        for (int i = 0; i < 8; i++) {
            double ang = Math.toRadians(22.5 + 45.0 * i);
            float px = cx + (float) (Math.cos(ang) * r);
            float py = cy + (float) (Math.sin(ang) * r);
            if (i == 0) out.moveTo(px, py);
            else out.lineTo(px, py);
        }
        out.close();
    }

    private void buildPointedBarPath(Path out, RectF rect) {
        float bevel = Math.min(rect.height() * 0.44f, dp(13f));
        float midY = rect.centerY();
        out.reset();
        out.moveTo(rect.left, midY);
        out.lineTo(rect.left + bevel, rect.top);
        out.lineTo(rect.right - bevel, rect.top);
        out.lineTo(rect.right, midY);
        out.lineTo(rect.right - bevel, rect.bottom);
        out.lineTo(rect.left + bevel, rect.bottom);
        out.close();
    }

    private void drawPortraitDeckBackdrop(Canvas canvas, int w, int h) {
        // Pure pitch-black base
        canvas.drawRect(0f, deckTopY, w, h, deckBgPaint);

        // Subtle Snakes wireframe perspective grid continuing below the viewport
        float deckH = Math.max(1f, h - deckTopY);
        float cx = w * 0.5f;
        int rows = 7;
        for (int i = 1; i <= rows; i++) {
            float t = i / (float) rows;
            float y = deckTopY + deckH * (t * t);
            int a = Math.min(72, Math.max(14, Math.round(t * 72f)));
            deckGridPaint.setColor(Color.argb(a, 78, 88, 178));
            canvas.drawLine(0f, y, w, y, deckGridPaint);
        }
        int halfCols = 6;
        float stepTop = w * 0.12f;
        for (int c = -halfCols; c <= halfCols; c++) {
            float x0 = cx + c * stepTop;
            float x1 = cx + c * (stepTop * 1.9f);
            int a = Math.max(16, 62 - Math.abs(c) * 7);
            deckGridPaint.setColor(Color.argb(a, 72, 82, 168));
            canvas.drawLine(x0, deckTopY, x1, h, deckGridPaint);
        }

        // Subtle top fade so grid emerges cleanly below the glowing rail
        if (lastDeckShaderTop != deckTopY || lastDeckShaderH != h) {
            lastDeckShaderTop = deckTopY;
            lastDeckShaderH = h;
            deckFadePaint.setShader(new LinearGradient(
                    0f, deckTopY, 0f, deckTopY + dp(46),
                    new int[] { Color.argb(200, 0, 0, 0), Color.TRANSPARENT },
                    null, Shader.TileMode.CLAMP));
        }
        canvas.drawRect(0f, deckTopY, w, deckTopY + dp(46), deckFadePaint);

        // Signature Snakes cobalt horizontal wing-rail divider separating viewport & deck
        deckRailPaint.setColor(Color.rgb(20, 18, 110));
        canvas.drawRect(0f, deckTopY - dp(1.5f), w, deckTopY + dp(2.5f), deckRailPaint);
        deckGridPaint.setColor(Color.rgb(126, 134, 255));
        canvas.drawLine(0f, deckTopY, w, deckTopY, deckGridPaint);
    }

    @Override
    protected void onDraw(Canvas canvas) {
        super.onDraw(canvas);
        int w = getWidth();
        int h = getHeight();
        if (w <= 0 || h <= 0) return;

        if (!controlsVisible) {
            drawHexBarButton(canvas, btnSettings, isPointerOn(ControlId.BTN_SETTINGS), false, 115);
            return;
        }

        boolean solidDeck = isPortrait;
        if (isPortrait) {
            drawPortraitDeckBackdrop(canvas, w, h);
            // Subtle horizontal cobalt rail connecting softkeys like Snakes' menu row!
            float railY = btnSettings.rect.centerY();
            deckRailPaint.setColor(Color.argb(145, 20, 16, 114));
            canvas.drawRect(0f, railY - dp(2.2f), w, railY + dp(2.2f), deckRailPaint);
            deckGridPaint.setColor(Color.argb(120, 100, 108, 220));
            canvas.drawLine(0f, railY - dp(2.2f), w, railY - dp(2.2f), deckGridPaint);
            canvas.drawLine(0f, railY + dp(2.2f), w, railY + dp(2.2f), deckGridPaint);
        }

        drawDpad(canvas, solidDeck);
        drawHexActionButton(canvas, btnBoost, solidDeck);
        drawHexActionButton(canvas, btnOk, solidDeck);
        drawHexActionButton(canvas, btnAct, solidDeck);
        drawHexBarButton(canvas, btnSoftL, isKeyHeld(btnSoftL.scanCode), solidDeck, 255);
        drawHexBarButton(canvas, btnSoftR, isKeyHeld(btnSoftR.scanCode), solidDeck, 255);
        drawHexBarButton(canvas, btnSettings, isPointerOn(ControlId.BTN_SETTINGS), solidDeck, 255);
    }

    private boolean isPointerOn(ControlId id) {
        for (int i = 0; i < pointers.size(); i++) {
            if (pointers.valueAt(i).target == id) return true;
        }
        return false;
    }

    private void drawDpad(Canvas canvas, boolean solidDeck) {
        if (dpadR <= 0f) return;

        // Outer octagonal wireframe housing (matches Snakes' angular 3D geometry)
        buildOctagonPath(shapePath, dpadCx, dpadCy, dpadR);
        fillPaint.setColor(Color.argb(alphaScaled(solidDeck ? 225 : 118, solidDeck), 9, 9, 36));
        canvas.drawPath(shapePath, fillPaint);

        strokePaint.setStrokeWidth(dp(1.6f));
        strokePaint.setColor(Color.argb(alphaScaled(solidDeck ? 215 : 165, solidDeck), 78, 86, 198));
        canvas.drawPath(shapePath, strokePaint);

        // Subtle inner octagon wireframe rim
        buildOctagonPath(innerPath, dpadCx, dpadCy, dpadR * 0.90f);
        strokePaint.setStrokeWidth(dp(0.9f));
        strokePaint.setColor(Color.argb(alphaScaled(solidDeck ? 95 : 70, solidDeck), 130, 138, 255));
        canvas.drawPath(innerPath, strokePaint);

        // Sharp chamfered cross arms
        float armW = dpadR * 0.46f;
        float armLen = dpadR * 0.84f;
        float ch = dp(4.5f);
        fillPaint.setColor(Color.argb(alphaScaled(solidDeck ? 235 : 140, solidDeck), 18, 14, 96));
        strokePaint.setStrokeWidth(dp(1.2f));
        strokePaint.setColor(Color.argb(alphaScaled(solidDeck ? 175 : 135, solidDeck), 104, 112, 232));

        // Cross polygon path (clean 12-vertex wireframe plus)
        float hw = armW * 0.5f;
        shapePath.reset();
        shapePath.moveTo(dpadCx - hw, dpadCy - armLen + ch);
        shapePath.lineTo(dpadCx - hw + ch, dpadCy - armLen);
        shapePath.lineTo(dpadCx + hw - ch, dpadCy - armLen);
        shapePath.lineTo(dpadCx + hw, dpadCy - armLen + ch);
        shapePath.lineTo(dpadCx + hw, dpadCy - hw);
        shapePath.lineTo(dpadCx + armLen - ch, dpadCy - hw);
        shapePath.lineTo(dpadCx + armLen, dpadCy - hw + ch);
        shapePath.lineTo(dpadCx + armLen, dpadCy + hw - ch);
        shapePath.lineTo(dpadCx + armLen - ch, dpadCy + hw);
        shapePath.lineTo(dpadCx + hw, dpadCy + hw);
        shapePath.lineTo(dpadCx + hw, dpadCy + armLen - ch);
        shapePath.lineTo(dpadCx + hw - ch, dpadCy + armLen);
        shapePath.lineTo(dpadCx - hw + ch, dpadCy + armLen);
        shapePath.lineTo(dpadCx - hw, dpadCy + armLen - ch);
        shapePath.lineTo(dpadCx - hw, dpadCy + hw);
        shapePath.lineTo(dpadCx - armLen + ch, dpadCy + hw);
        shapePath.lineTo(dpadCx - armLen, dpadCy + hw - ch);
        shapePath.lineTo(dpadCx - armLen, dpadCy - hw + ch);
        shapePath.lineTo(dpadCx - armLen + ch, dpadCy - hw);
        shapePath.lineTo(dpadCx - hw, dpadCy - hw);
        shapePath.close();

        canvas.drawPath(shapePath, fillPaint);
        canvas.drawPath(shapePath, strokePaint);

        // Directional chevrons + active glow
        drawDpadArrow(canvas, SnakesNative.SCAN_UP,    dpadCx, dpadCy - dpadR * 0.56f, 0f, solidDeck);
        drawDpadArrow(canvas, SnakesNative.SCAN_DOWN,  dpadCx, dpadCy + dpadR * 0.56f, 180f, solidDeck);
        drawDpadArrow(canvas, SnakesNative.SCAN_LEFT,  dpadCx - dpadR * 0.56f, dpadCy, -90f, solidDeck);
        drawDpadArrow(canvas, SnakesNative.SCAN_RIGHT, dpadCx + dpadR * 0.56f, dpadCy, 90f, solidDeck);

        // Center diamond wireframe hub
        float hr = dpadR * 0.16f;
        shapePath.reset();
        shapePath.moveTo(dpadCx, dpadCy - hr);
        shapePath.lineTo(dpadCx + hr, dpadCy);
        shapePath.lineTo(dpadCx, dpadCy + hr);
        shapePath.lineTo(dpadCx - hr, dpadCy);
        shapePath.close();
        fillPaint.setColor(Color.argb(alphaScaled(solidDeck ? 240 : 140, solidDeck), 7, 7, 26));
        strokePaint.setColor(Color.argb(alphaScaled(solidDeck ? 160 : 120, solidDeck), 120, 128, 240));
        strokePaint.setStrokeWidth(dp(1.0f));
        canvas.drawPath(shapePath, fillPaint);
        canvas.drawPath(shapePath, strokePaint);
    }

    private void drawDpadArrow(Canvas canvas, int scan, float cx, float cy, float deg, boolean solidDeck) {
        boolean active = (activeDpadScan == scan) || isKeyHeld(scan);
        if (active) {
            buildHexPath(shapePath, cx, cy, dpadR * 0.21f);
            fillPaint.setColor(Color.argb(alphaScaled(155, solidDeck), 128, 138, 255));
            canvas.drawPath(shapePath, fillPaint);
            arrowPaint.setColor(SnakesUi.TEXT_WHITE);
        } else {
            arrowPaint.setColor(Color.argb(alphaScaled(solidDeck ? 225 : 200, solidDeck), 188, 196, 255));
        }

        float sz = dpadR * 0.135f;
        canvas.save();
        canvas.translate(cx, cy);
        canvas.rotate(deg);
        arrowPath.reset();
        arrowPath.moveTo(0f, -sz);
        arrowPath.lineTo(sz * 0.94f, sz * 0.65f);
        arrowPath.lineTo(0f, sz * 0.28f);
        arrowPath.lineTo(-sz * 0.94f, sz * 0.65f);
        arrowPath.close();
        canvas.drawPath(arrowPath, arrowPaint);
        canvas.restore();
    }

    private void drawHexActionButton(Canvas canvas, ButtonSpec b, boolean solidDeck) {
        boolean pressed = isKeyHeld(b.scanCode);
        int ar = Color.red(b.accentColor);
        int ag = Color.green(b.accentColor);
        int ab = Color.blue(b.accentColor);

        int fr = Color.red(b.fillTintColor);
        int fg = Color.green(b.fillTintColor);
        int fb = Color.blue(b.fillTintColor);

        buildHexPath(shapePath, b.cx, b.cy, b.radius);

        if (pressed) {
            fillPaint.setColor(Color.argb(alphaScaled(210, solidDeck), ar, ag, ab));
            glowPaint.setColor(Color.argb(alphaScaled(120, solidDeck), ar, ag, ab));
            glowPaint.setStrokeWidth(dp(5.0f));
            canvas.drawPath(shapePath, glowPaint);
            strokePaint.setColor(SnakesUi.TEXT_WHITE);
        } else {
            fillPaint.setColor(Color.argb(alphaScaled(solidDeck ? 232 : 138, solidDeck), fr, fg, fb));
            strokePaint.setColor(Color.argb(alphaScaled(solidDeck ? 225 : 190, solidDeck), ar, ag, ab));
        }
        canvas.drawPath(shapePath, fillPaint);

        strokePaint.setStrokeWidth(dp(pressed ? 2.4f : 1.7f));
        canvas.drawPath(shapePath, strokePaint);

        // Inner subtle wireframe hex bevel
        if (!pressed) {
            buildHexPath(innerPath, b.cx, b.cy, b.radius * 0.84f);
            strokePaint.setStrokeWidth(dp(0.85f));
            strokePaint.setColor(Color.argb(alphaScaled(solidDeck ? 85 : 65, solidDeck), ar, ag, ab));
            canvas.drawPath(innerPath, strokePaint);
        }

        textPaint.setTextSize(b.radius * (b.label.length() > 3 ? 0.34f : 0.44f));
        textPaint.setColor(pressed
                ? Color.rgb(6, 10, 24)
                : Color.argb(alphaScaled(248, solidDeck), 236, 240, 255));

        if (b.sublabel != null) {
            canvas.drawText(b.label, b.cx, b.cy + textPaint.getTextSize() * 0.14f, textPaint);
            subTextPaint.setTextSize(b.radius * 0.28f);
            subTextPaint.setColor(pressed
                    ? Color.rgb(8, 16, 36)
                    : Color.argb(alphaScaled(215, solidDeck), ar, ag, ab));
            canvas.drawText(b.sublabel, b.cx, b.cy + b.radius * 0.50f, subTextPaint);
        } else {
            canvas.drawText(b.label, b.cx, b.cy + textPaint.getTextSize() * 0.35f, textPaint);
        }
    }

    private void drawHexBarButton(Canvas canvas, ButtonSpec b, boolean pressed, boolean solidDeck, int maxAlpha) {
        buildPointedBarPath(shapePath, b.rect);
        int ar = Color.red(b.accentColor);
        int ag = Color.green(b.accentColor);
        int ab = Color.blue(b.accentColor);
        int fr = Color.red(b.fillTintColor);
        int fg = Color.green(b.fillTintColor);
        int fb = Color.blue(b.fillTintColor);

        int alphaBase = Math.min(maxAlpha, alphaScaled(solidDeck ? 235 : 150, solidDeck));
        if (pressed) {
            fillPaint.setColor(Color.argb(Math.min(255, alphaBase + 45), 38, 34, 186));
            glowPaint.setColor(Color.argb(Math.min(maxAlpha, 110), ar, ag, ab));
            glowPaint.setStrokeWidth(dp(4.0f));
            canvas.drawPath(shapePath, glowPaint);
            strokePaint.setColor(SnakesUi.TEXT_WHITE);
        } else {
            fillPaint.setColor(Color.argb(alphaBase, fr, fg, fb));
            strokePaint.setColor(Color.argb(Math.min(maxAlpha, alphaScaled(215, solidDeck)), ar, ag, ab));
        }
        strokePaint.setStrokeWidth(dp(pressed ? 2.0f : 1.35f));
        canvas.drawPath(shapePath, fillPaint);
        canvas.drawPath(shapePath, strokePaint);

        textPaint.setTextSize(b.rect.height() * 0.37f);
        textPaint.setColor(pressed
                ? SnakesUi.TEXT_WHITE
                : Color.argb(Math.min(maxAlpha, alphaScaled(245, solidDeck)), 214, 220, 255));
        Paint.FontMetrics fm = textPaint.getFontMetrics();
        float textY = b.rect.centerY() - (fm.ascent + fm.descent) * 0.5f;
        canvas.drawText(b.label, b.rect.centerX(), textY, textPaint);
    }
}
