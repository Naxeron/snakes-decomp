package com.snakesdecomp.android;

import android.content.Context;
import android.graphics.Canvas;
import android.graphics.Color;
import android.graphics.LinearGradient;
import android.graphics.Paint;
import android.graphics.Path;
import android.graphics.RadialGradient;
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
 * Clean, understated tactile multi-touch overlay designed to complement Snakes HD:
 *   - Portrait: matte pitch-black control deck below the 4:5 HD viewport separated by a single
 *     hairline cobalt divider (no distracting wireframe clutter under the thumbs)
 *   - Landscape: subtle translucent floating controls over edge-to-edge widescreen 3D
 *   - Precision circular D-pad with crisp directional chevrons, cohesive circular action buttons
 *     (OK, crimson BOOST 5, subtle cyan ITEM 7), and crisp vector icons for Settings & Pause.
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
        final boolean isCircularAction;
        final RectF rect = new RectF();
        float cx, cy, radius;
        final int accentColor;
        final int baseFill;

        ButtonSpec(ControlId id, String label, String sublabel, int scan, int key,
                   boolean isCircularAction, int accent, int baseFill) {
            this.id = id;
            this.label = label;
            this.sublabel = sublabel;
            this.scanCode = scan;
            this.keyCode = key;
            this.isCircularAction = isCircularAction;
            this.accentColor = accent;
            this.baseFill = baseFill;
        }

        boolean hitTest(float x, float y, float slop) {
            if (isCircularAction) {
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
    private final Paint hairlinePaint = new Paint(Paint.ANTI_ALIAS_FLAG);
    private final Paint fillPaint = new Paint(Paint.ANTI_ALIAS_FLAG);
    private final Paint strokePaint = new Paint(Paint.ANTI_ALIAS_FLAG);
    private final Paint iconPaint = new Paint(Paint.ANTI_ALIAS_FLAG);
    private final Paint textPaint = new Paint(Paint.ANTI_ALIAS_FLAG);
    private final Paint subTextPaint = new Paint(Paint.ANTI_ALIAS_FLAG);
    private final Paint glowPaint = new Paint(Paint.ANTI_ALIAS_FLAG);
    private final Path arrowPath = new Path();
    private final RectF tmpRect = new RectF();

    private float lastDeckTop = -1f;
    private int lastDeckH = -1;

    public TouchOverlayView(Context context, Listener listener) {
        super(context);
        this.listener = listener;
        this.density = context.getResources().getDisplayMetrics().density;

        btnBoost = new ButtonSpec(ControlId.BTN_BOOST, "BOOST", "5",
                SnakesNative.SCAN_BOOST, SnakesNative.KEY_BOOST, true,
                Color.rgb(228, 72, 88), Color.rgb(32, 11, 20));
        btnOk = new ButtonSpec(ControlId.BTN_OK, "OK", null,
                SnakesNative.SCAN_SELECT, SnakesNative.KEY_SELECT, true,
                SnakesUi.HEX_OUTLINE_ACTIVE, Color.rgb(19, 16, 84));
        btnAct = new ButtonSpec(ControlId.BTN_ACT, "ITEM", "7",
                SnakesNative.SCAN_SECONDARY, SnakesNative.KEY_SECONDARY, true,
                SnakesUi.ACCENT_CYAN, Color.rgb(11, 26, 46));

        btnSoftL = new ButtonSpec(ControlId.BTN_SOFT_L, "Menu", null,
                SnakesNative.SCAN_SOFT_L, SnakesNative.KEY_SOFT_L, false,
                SnakesUi.HEX_OUTLINE_ACTIVE, Color.rgb(15, 16, 42));
        btnSoftR = new ButtonSpec(ControlId.BTN_SOFT_R, "Pause", null,
                SnakesNative.SCAN_SOFT_R, SnakesNative.KEY_SOFT_R, false,
                SnakesUi.HEX_OUTLINE_ACTIVE, Color.rgb(15, 16, 42));
        btnSettings = new ButtonSpec(ControlId.BTN_SETTINGS, "", null,
                0, 0, false,
                SnakesUi.HEX_OUTLINE_ACTIVE, Color.rgb(15, 16, 42));

        buttons.add(btnBoost);
        buttons.add(btnOk);
        buttons.add(btnAct);
        buttons.add(btnSoftL);
        buttons.add(btnSoftR);
        buttons.add(btnSettings);

        hairlinePaint.setStyle(Paint.Style.STROKE);
        hairlinePaint.setStrokeWidth(dp(1.0f));

        fillPaint.setStyle(Paint.Style.FILL);
        strokePaint.setStyle(Paint.Style.STROKE);

        iconPaint.setStyle(Paint.Style.STROKE);
        iconPaint.setStrokeCap(Paint.Cap.ROUND);
        iconPaint.setStrokeJoin(Paint.Join.ROUND);

        textPaint.setTypeface(SnakesUi.mediumTypeface());
        textPaint.setTextAlign(Paint.Align.CENTER);
        textPaint.setLetterSpacing(0.04f);

        subTextPaint.setTypeface(SnakesUi.mediumTypeface());
        subTextPaint.setTextAlign(Paint.Align.CENTER);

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
                float deckH = Math.max(dp(244), Math.min(dp(330), usableH * 0.42f));
                float minGameH = Math.min(w * (208f / 176f) * 0.72f, usableH * 0.51f);
                if (usableH - deckH < minGameH) {
                    deckH = Math.max(dp(208), usableH - minGameH);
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

                // Clean top utility strip inside deck
                float padX = Math.max(dp(16), Math.max(insetLeft, insetRight) + dp(10));
                float pillH = dp(32);
                float pillY = deckTopY + dp(14);
                float softW = Math.min(dp(92), (w - padX * 2f) * 0.28f);
                float gearW = dp(40);

                btnSoftL.rect.set(padX, pillY, padX + softW, pillY + pillH);
                btnSoftR.rect.set(w - padX - softW, pillY, w - padX, pillY + pillH);
                btnSettings.rect.set((w - gearW) * 0.5f, pillY, (w + gearW) * 0.5f, pillY + pillH);

                // Main tactile controls area
                float mainTop = pillY + pillH + dp(10);
                float mainBottom = h - insetBottom - dp(12);
                float mainCy = (mainTop + mainBottom) * 0.5f;
                float mainAvailH = Math.max(dp(130), mainBottom - mainTop);

                dpadR = Math.min(dp(72), Math.min(mainAvailH * 0.44f, w * 0.205f));
                dpadCx = padX + dpadR + dp(6);
                dpadCy = mainCy;

                float boostR = Math.min(dp(36), dpadR * 0.50f);
                float okR    = Math.min(dp(29), dpadR * 0.41f);
                float actR   = Math.min(dp(26), dpadR * 0.37f);
                float gap    = dp(14);

                float rightAnchorX = w - padX - boostR - dp(4);
                btnBoost.cx = rightAnchorX;
                btnBoost.cy = mainCy + boostR * 0.52f;
                btnBoost.radius = boostR;

                float okDist = boostR + okR + gap;
                btnOk.cx = btnBoost.cx - okDist * 0.90f;
                btnOk.cy = btnBoost.cy - okDist * 0.44f;
                btnOk.radius = okR;

                float actDist = boostR + actR + gap;
                btnAct.cx = btnBoost.cx - dp(4);
                btnAct.cy = btnBoost.cy - actDist;
                btnAct.radius = actR;
            } else {
                deckTopY = h;
                dpadR = 0f;
                float gearSz = dp(34);
                float right = w - insetRight - dp(12);
                float top = insetTop + dp(10);
                btnSettings.rect.set(right - gearSz, top, right, top + gearSz);
            }
        } else {
            // Landscape: edge-to-edge widescreen 3D viewport
            deckTopY = h;
            float leftEdge = insetLeft + dp(18);
            float rightEdge = w - insetRight - dp(18);
            float topEdge = insetTop + dp(12);
            float bottomEdge = h - insetBottom - dp(16);

            if (controlsVisible) {
                float pillH = dp(30);
                float softW = dp(82);
                float gearW = dp(36);

                btnSoftL.rect.set(leftEdge, topEdge, leftEdge + softW, topEdge + pillH);
                btnSettings.rect.set(leftEdge + softW + dp(8), topEdge,
                        leftEdge + softW + dp(8) + gearW, topEdge + pillH);
                btnSoftR.rect.set(rightEdge - softW, topEdge, rightEdge, topEdge + pillH);

                dpadR = Math.min(dp(66), Math.min(h * 0.21f, w * 0.105f));
                dpadCx = leftEdge + dpadR + dp(4);
                dpadCy = bottomEdge - dpadR - dp(4);

                float boostR = Math.min(dp(34), dpadR * 0.51f);
                float okR    = Math.min(dp(27), dpadR * 0.41f);
                float actR   = Math.min(dp(24), dpadR * 0.37f);
                float gap    = dp(13);

                btnBoost.cx = rightEdge - boostR - dp(4);
                btnBoost.cy = bottomEdge - boostR - dp(4);
                btnBoost.radius = boostR;

                float okDist = boostR + okR + gap;
                btnOk.cx = btnBoost.cx - okDist * 0.92f;
                btnOk.cy = btnBoost.cy - okDist * 0.38f;
                btnOk.radius = okR;

                float actDist = boostR + actR + gap;
                btnAct.cx = btnBoost.cx - dp(4);
                btnAct.cy = btnBoost.cy - actDist;
                btnAct.radius = actR;
            } else {
                dpadR = 0f;
                float gearSz = dp(34);
                btnSettings.rect.set(rightEdge - gearSz, topEdge, rightEdge, topEdge + gearSz);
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

    private boolean isPointerOn(ControlId id) {
        for (int i = 0; i < pointers.size(); i++) {
            if (pointers.valueAt(i).target == id) return true;
        }
        return false;
    }

    @Override
    protected void onDraw(Canvas canvas) {
        super.onDraw(canvas);
        int w = getWidth();
        int h = getHeight();
        if (w <= 0 || h <= 0) return;

        if (!controlsVisible) {
            drawPillButton(canvas, btnSettings, isPointerOn(ControlId.BTN_SETTINGS), false, 130);
            return;
        }

        boolean solidDeck = isPortrait;
        if (isPortrait) {
            if (lastDeckTop != deckTopY || lastDeckH != h) {
                lastDeckTop = deckTopY;
                lastDeckH = h;
                deckBgPaint.setShader(new LinearGradient(
                        0f, deckTopY, 0f, h,
                        new int[] { Color.rgb(7, 8, 22), Color.rgb(0, 0, 0) },
                        null, Shader.TileMode.CLAMP));
            }
            canvas.drawRect(0f, deckTopY, w, h, deckBgPaint);

            // Single refined cobalt hairline divider separating game viewport and control deck
            hairlinePaint.setColor(Color.rgb(44, 50, 140));
            canvas.drawLine(0f, deckTopY, w, deckTopY, hairlinePaint);
        }

        drawDpad(canvas, solidDeck);
        drawActionButton(canvas, btnBoost, solidDeck);
        drawActionButton(canvas, btnOk, solidDeck);
        drawActionButton(canvas, btnAct, solidDeck);
        drawPillButton(canvas, btnSoftL, isKeyHeld(btnSoftL.scanCode), solidDeck, 255);
        drawPillButton(canvas, btnSoftR, isKeyHeld(btnSoftR.scanCode), solidDeck, 255);
        drawPillButton(canvas, btnSettings, isPointerOn(ControlId.BTN_SETTINGS), solidDeck, 255);
    }

    private void drawDpad(Canvas canvas, boolean solidDeck) {
        if (dpadR <= 0f) return;

        // Clean circular matte housing
        fillPaint.setColor(Color.argb(alphaScaled(solidDeck ? 240 : 120, solidDeck), 10, 11, 28));
        canvas.drawCircle(dpadCx, dpadCy, dpadR, fillPaint);

        strokePaint.setStrokeWidth(dp(1.2f));
        strokePaint.setColor(Color.argb(alphaScaled(solidDeck ? 170 : 135, solidDeck), 56, 62, 148));
        canvas.drawCircle(dpadCx, dpadCy, dpadR, strokePaint);

        // Clean soft-rounded directional cross
        float armW = dpadR * 0.44f;
        float armLen = dpadR * 0.80f;
        float cornerR = dp(7f);
        fillPaint.setColor(Color.argb(alphaScaled(solidDeck ? 245 : 145, solidDeck), 18, 19, 54));
        tmpRect.set(dpadCx - armW * 0.5f, dpadCy - armLen, dpadCx + armW * 0.5f, dpadCy + armLen);
        canvas.drawRoundRect(tmpRect, cornerR, cornerR, fillPaint);
        tmpRect.set(dpadCx - armLen, dpadCy - armW * 0.5f, dpadCx + armLen, dpadCy + armW * 0.5f);
        canvas.drawRoundRect(tmpRect, cornerR, cornerR, fillPaint);

        // Active directional highlight glow
        drawDpadDirection(canvas, SnakesNative.SCAN_UP,    dpadCx, dpadCy - dpadR * 0.54f, 0f, solidDeck);
        drawDpadDirection(canvas, SnakesNative.SCAN_DOWN,  dpadCx, dpadCy + dpadR * 0.54f, 180f, solidDeck);
        drawDpadDirection(canvas, SnakesNative.SCAN_LEFT,  dpadCx - dpadR * 0.54f, dpadCy, -90f, solidDeck);
        drawDpadDirection(canvas, SnakesNative.SCAN_RIGHT, dpadCx + dpadR * 0.54f, dpadCy, 90f, solidDeck);

        // Subtle recessed center thumb well
        fillPaint.setColor(Color.argb(alphaScaled(solidDeck ? 245 : 150, solidDeck), 11, 12, 34));
        canvas.drawCircle(dpadCx, dpadCy, dpadR * 0.16f, fillPaint);
        strokePaint.setStrokeWidth(dp(0.9f));
        strokePaint.setColor(Color.argb(alphaScaled(solidDeck ? 110 : 85, solidDeck), 80, 88, 182));
        canvas.drawCircle(dpadCx, dpadCy, dpadR * 0.16f, strokePaint);
    }

    private void drawDpadDirection(Canvas canvas, int scan, float cx, float cy, float deg, boolean solidDeck) {
        boolean active = (activeDpadScan == scan) || isKeyHeld(scan);
        if (active) {
            glowPaint.setShader(new RadialGradient(
                    cx, cy, dpadR * 0.34f,
                    new int[] {
                            Color.argb(alphaScaled(195, solidDeck), 98, 108, 255),
                            Color.TRANSPARENT
                    },
                    null, Shader.TileMode.CLAMP));
            canvas.drawCircle(cx, cy, dpadR * 0.34f, glowPaint);
            glowPaint.setShader(null);
            fillPaint.setColor(SnakesUi.TEXT_WHITE);
        } else {
            fillPaint.setColor(Color.argb(alphaScaled(solidDeck ? 190 : 175, solidDeck), 156, 164, 228));
        }

        float sz = dpadR * 0.115f;
        canvas.save();
        canvas.translate(cx, cy);
        canvas.rotate(deg);
        arrowPath.reset();
        arrowPath.moveTo(0f, -sz);
        arrowPath.lineTo(sz * 0.92f, sz * 0.62f);
        arrowPath.lineTo(-sz * 0.92f, sz * 0.62f);
        arrowPath.close();
        canvas.drawPath(arrowPath, fillPaint);
        canvas.restore();
    }

    private void drawActionButton(Canvas canvas, ButtonSpec b, boolean solidDeck) {
        boolean pressed = isKeyHeld(b.scanCode);
        int ar = Color.red(b.accentColor);
        int ag = Color.green(b.accentColor);
        int ab = Color.blue(b.accentColor);

        int fr = Color.red(b.baseFill);
        int fg = Color.green(b.baseFill);
        int fb = Color.blue(b.baseFill);

        if (pressed) {
            fillPaint.setColor(Color.argb(alphaScaled(solidDeck ? 215 : 185, solidDeck),
                    Math.min(255, (fr + ar) / 2),
                    Math.min(255, (fg + ag) / 2),
                    Math.min(255, (fb + ab) / 2)));
        } else {
            fillPaint.setColor(Color.argb(alphaScaled(solidDeck ? 235 : 130, solidDeck), fr, fg, fb));
        }
        canvas.drawCircle(b.cx, b.cy, b.radius, fillPaint);

        strokePaint.setStrokeWidth(dp(pressed ? 1.8f : 1.25f));
        strokePaint.setColor(Color.argb(alphaScaled(pressed ? 255 : (solidDeck ? 195 : 165), solidDeck), ar, ag, ab));
        canvas.drawCircle(b.cx, b.cy, b.radius, strokePaint);

        int textAlpha = alphaScaled(pressed ? 255 : (solidDeck ? 235 : 210), solidDeck);
        textPaint.setColor(pressed
                ? Color.argb(textAlpha, 255, 255, 255)
                : Color.argb(textAlpha,
                        Math.min(255, ar + 50), Math.min(255, ag + 50), Math.min(255, ab + 50)));
        textPaint.setTextSize(b.radius * (b.label.length() > 3 ? 0.34f : 0.44f));

        Paint.FontMetrics fm = textPaint.getFontMetrics();
        if (b.sublabel != null) {
            float mainY = b.cy - b.radius * 0.08f - (fm.ascent + fm.descent) * 0.5f;
            canvas.drawText(b.label, b.cx, mainY, textPaint);

            subTextPaint.setColor(Color.argb(alphaScaled(solidDeck ? 135 : 120, solidDeck), 186, 194, 240));
            subTextPaint.setTextSize(b.radius * 0.27f);
            Paint.FontMetrics sfm = subTextPaint.getFontMetrics();
            float subY = b.cy + b.radius * 0.38f - (sfm.ascent + sfm.descent) * 0.5f;
            canvas.drawText(b.sublabel, b.cx, subY, subTextPaint);
        } else {
            float mainY = b.cy - (fm.ascent + fm.descent) * 0.5f;
            canvas.drawText(b.label, b.cx, mainY, textPaint);
        }
    }

    private void drawPillButton(Canvas canvas, ButtonSpec b, boolean pressed, boolean solidDeck, int extraAlpha) {
        int scale = solidDeck ? extraAlpha : Math.min(extraAlpha, (extraAlpha * landscapeOpacityPct) / 100);
        float rad = b.rect.height() * 0.5f;

        if (pressed) {
            fillPaint.setColor(Color.argb(Math.min(255, (scale * 225) / 255), 34, 28, 152));
            strokePaint.setColor(Color.argb(scale, 206, 212, 255));
        } else {
            fillPaint.setColor(Color.argb(Math.min(255, (scale * (solidDeck ? 215 : 125)) / 255), 14, 15, 42));
            strokePaint.setColor(Color.argb(Math.min(255, (scale * (solidDeck ? 150 : 125)) / 255), 62, 68, 156));
        }
        strokePaint.setStrokeWidth(dp(pressed ? 1.4f : 1.0f));
        canvas.drawRoundRect(b.rect, rad, rad, fillPaint);
        canvas.drawRoundRect(b.rect, rad, rad, strokePaint);

        int fgCol = pressed
                ? Color.argb(scale, 255, 255, 255)
                : Color.argb(Math.min(255, (scale * 220) / 255), 192, 198, 244);

        if (b.id == ControlId.BTN_SETTINGS) {
            drawGearIcon(canvas, b.rect.centerX(), b.rect.centerY(), dp(7.2f), fgCol);
        } else if (b.id == ControlId.BTN_SOFT_R) {
            // Crisp pause bars + label
            float cy = b.rect.centerY();
            textPaint.setColor(fgCol);
            textPaint.setTextSize(dp(11.5f));
            Paint.FontMetrics fm = textPaint.getFontMetrics();
            float textY = cy - (fm.ascent + fm.descent) * 0.5f;
            float iconX = b.rect.centerX() - dp(22f);
            fillPaint.setColor(fgCol);
            float barH = dp(9f);
            float barW = dp(2.2f);
            canvas.drawRect(iconX - dp(3f), cy - barH * 0.5f, iconX - dp(3f) + barW, cy + barH * 0.5f, fillPaint);
            canvas.drawRect(iconX + dp(1.2f), cy - barH * 0.5f, iconX + dp(1.2f) + barW, cy + barH * 0.5f, fillPaint);
            canvas.drawText(b.label, b.rect.centerX() + dp(6f), textY, textPaint);
        } else {
            textPaint.setColor(fgCol);
            textPaint.setTextSize(dp(11.5f));
            Paint.FontMetrics fm = textPaint.getFontMetrics();
            float textY = b.rect.centerY() - (fm.ascent + fm.descent) * 0.5f;
            canvas.drawText(b.label, b.rect.centerX(), textY, textPaint);
        }
    }

    private void drawGearIcon(Canvas canvas, float cx, float cy, float r, int color) {
        iconPaint.setColor(color);
        iconPaint.setStrokeWidth(dp(2.0f));
        canvas.drawCircle(cx, cy, r * 0.56f, iconPaint);
        float innerR = r * 0.64f;
        float outerR = r * 0.98f;
        iconPaint.setStrokeWidth(dp(2.3f));
        iconPaint.setStrokeCap(Paint.Cap.BUTT);
        for (int i = 0; i < 8; i++) {
            double ang = Math.toRadians(i * 45.0);
            float cos = (float) Math.cos(ang);
            float sin = (float) Math.sin(ang);
            canvas.drawLine(cx + cos * innerR, cy + sin * innerR,
                    cx + cos * outerR, cy + sin * outerR, iconPaint);
        }
        iconPaint.setStrokeCap(Paint.Cap.ROUND);
    }
}
