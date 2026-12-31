package com.snakesdecomp.android;

import android.content.Context;
import android.graphics.Canvas;
import android.graphics.Color;
import android.graphics.Paint;
import android.graphics.Path;
import android.graphics.RectF;
import android.util.SparseArray;
import android.view.HapticFeedbackConstants;
import android.view.MotionEvent;
import android.view.View;

import java.util.ArrayList;
import java.util.HashMap;
import java.util.List;
import java.util.Map;

/**
 * Adaptive multi-touch controller overlay supporting BOTH Portrait (Nokia N70 / N-Gage deck below
 * an unobstructed 4:5 HD game viewport) and Landscape (translucent floating corner controls over
 * full-screen widescreen 3D Snakes).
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
        final boolean isCircle;
        final RectF rect = new RectF();
        float cx, cy, radius;
        int accentColor;

        ButtonSpec(ControlId id, String label, String sublabel, int scan, int key, boolean isCircle, int accent) {
            this.id = id;
            this.label = label;
            this.sublabel = sublabel;
            this.scanCode = scan;
            this.keyCode = key;
            this.isCircle = isCircle;
            this.accentColor = accent;
        }

        boolean hitTest(float x, float y, float slop) {
            if (isCircle) {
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

    // Paints
    private final Paint deckBgPaint = new Paint(Paint.ANTI_ALIAS_FLAG);
    private final Paint deckLinePaint = new Paint(Paint.ANTI_ALIAS_FLAG);
    private final Paint fillPaint = new Paint(Paint.ANTI_ALIAS_FLAG);
    private final Paint strokePaint = new Paint(Paint.ANTI_ALIAS_FLAG);
    private final Paint textPaint = new Paint(Paint.ANTI_ALIAS_FLAG);
    private final Paint subTextPaint = new Paint(Paint.ANTI_ALIAS_FLAG);
    private final Paint arrowPaint = new Paint(Paint.ANTI_ALIAS_FLAG);
    private final Path arrowPath = new Path();

    public TouchOverlayView(Context context, Listener listener) {
        super(context);
        this.listener = listener;
        this.density = context.getResources().getDisplayMetrics().density;

        btnBoost = new ButtonSpec(ControlId.BTN_BOOST, "BOOST", "5",
                SnakesNative.SCAN_BOOST, SnakesNative.KEY_BOOST, true, Color.rgb(46, 232, 108));
        btnOk = new ButtonSpec(ControlId.BTN_OK, "OK", null,
                SnakesNative.SCAN_SELECT, SnakesNative.KEY_SELECT, true, Color.rgb(56, 212, 255));
        btnAct = new ButtonSpec(ControlId.BTN_ACT, "ACT", "7",
                SnakesNative.SCAN_SECONDARY, SnakesNative.KEY_SECONDARY, true, Color.rgb(185, 204, 226));
        btnSoftL = new ButtonSpec(ControlId.BTN_SOFT_L, "L  OPT", null,
                SnakesNative.SCAN_SOFT_L, SnakesNative.KEY_SOFT_L, false, Color.rgb(147, 164, 188));
        btnSoftR = new ButtonSpec(ControlId.BTN_SOFT_R, "R  PAUSE", null,
                SnakesNative.SCAN_SOFT_R, SnakesNative.KEY_SOFT_R, false, Color.rgb(147, 164, 188));
        btnSettings = new ButtonSpec(ControlId.BTN_SETTINGS, "SET", null,
                0, 0, false, Color.rgb(147, 164, 188));

        buttons.add(btnBoost);
        buttons.add(btnOk);
        buttons.add(btnAct);
        buttons.add(btnSoftL);
        buttons.add(btnSoftR);
        buttons.add(btnSettings);

        deckBgPaint.setStyle(Paint.Style.FILL);
        deckBgPaint.setColor(Color.rgb(11, 16, 26));

        deckLinePaint.setStyle(Paint.Style.STROKE);
        deckLinePaint.setStrokeWidth(dp(1.2f));
        deckLinePaint.setColor(Color.rgb(34, 52, 74));

        fillPaint.setStyle(Paint.Style.FILL);
        strokePaint.setStyle(Paint.Style.STROKE);

        textPaint.setTextAlign(Paint.Align.CENTER);
        textPaint.setFakeBoldText(true);

        subTextPaint.setTextAlign(Paint.Align.CENTER);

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
                // Ensure the upper game viewport still has comfortable room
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

                // Layout Nokia N70 / N-Gage control deck below deckTopY
                float padX = Math.max(dp(16), Math.max(insetLeft, insetRight) + dp(10));
                float pillH = dp(34);
                float pillY = deckTopY + dp(12);
                float softW = Math.min(dp(104), (w - padX * 2f) * 0.30f);
                float setW = dp(58);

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

                float boostR = Math.min(dp(38), dpadR * 0.54f);
                float okR    = Math.min(dp(29), dpadR * 0.42f);
                float actR   = Math.min(dp(27), dpadR * 0.39f);

                float rightAnchorX = w - padX - boostR - dp(6);
                btnBoost.cx = rightAnchorX;
                btnBoost.cy = mainCy + boostR * 0.36f;
                btnBoost.radius = boostR;

                btnOk.cx = rightAnchorX - boostR * 1.62f;
                btnOk.cy = mainCy - okR * 0.38f;
                btnOk.radius = okR;

                btnAct.cx = rightAnchorX - boostR * 0.08f;
                btnAct.cy = mainCy - boostR * 1.48f;
                btnAct.radius = actR;
            } else {
                // Hidden controls in portrait: game centers cleanly across whole screen; subtle gear top-right
                deckTopY = h;
                dpadR = 0f;
                float setW = dp(52);
                float setH = dp(30);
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
                float pillH = dp(32);
                float softW = dp(92);
                float setW = dp(54);

                btnSoftL.rect.set(leftEdge, topEdge, leftEdge + softW, topEdge + pillH);
                btnSettings.rect.set(leftEdge + softW + dp(10), topEdge,
                        leftEdge + softW + dp(10) + setW, topEdge + pillH);
                btnSoftR.rect.set(rightEdge - softW, topEdge, rightEdge, topEdge + pillH);

                dpadR = Math.min(dp(68), Math.min(h * 0.22f, w * 0.11f));
                dpadCx = leftEdge + dpadR + dp(4);
                dpadCy = bottomEdge - dpadR - dp(4);

                float boostR = Math.min(dp(36), dpadR * 0.54f);
                float okR    = Math.min(dp(27), dpadR * 0.41f);
                float actR   = Math.min(dp(25), dpadR * 0.38f);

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
                float setW = dp(52);
                float setH = dp(30);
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

                // Always allow Settings pill even when touch controls are hidden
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

                // In portrait mode, consume touches inside the bottom deck area so they don't fall through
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

    @Override
    protected void onDraw(Canvas canvas) {
        super.onDraw(canvas);
        int w = getWidth();
        int h = getHeight();
        if (w <= 0 || h <= 0) return;

        if (!controlsVisible) {
            drawPillButton(canvas, btnSettings, false, false, 95);
            return;
        }

        boolean solidDeck = isPortrait;
        if (isPortrait) {
            // Draw Nokia/N-Gage inspired dark control deck strictly below the game viewport
            canvas.drawRect(0f, deckTopY, w, h, deckBgPaint);
            canvas.drawLine(0f, deckTopY, w, deckTopY, deckLinePaint);
        }

        drawDpad(canvas, solidDeck);
        drawCircleButton(canvas, btnBoost, solidDeck);
        drawCircleButton(canvas, btnOk, solidDeck);
        drawCircleButton(canvas, btnAct, solidDeck);
        drawPillButton(canvas, btnSoftL, isKeyHeld(btnSoftL.scanCode), solidDeck, 255);
        drawPillButton(canvas, btnSoftR, isKeyHeld(btnSoftR.scanCode), solidDeck, 255);
        drawPillButton(canvas, btnSettings, isPointerOn(ControlId.BTN_SETTINGS), solidDeck, 255);
    }

    private boolean isPointerOn(ControlId id) {
        for (int i = 0; i < pointers.size(); i++) {
            if (pointers.valueAt(i).target == id) return true;
        }
        return false;
    }

    private void drawDpad(Canvas canvas, boolean solidDeck) {
        if (dpadR <= 0f) return;

        // Outer ring background
        fillPaint.setColor(Color.argb(alphaScaled(solidDeck ? 230 : 125, solidDeck), 18, 26, 40));
        canvas.drawCircle(dpadCx, dpadCy, dpadR, fillPaint);

        strokePaint.setStrokeWidth(dp(1.8f));
        strokePaint.setColor(Color.argb(alphaScaled(solidDeck ? 210 : 155, solidDeck), 62, 86, 114));
        canvas.drawCircle(dpadCx, dpadCy, dpadR, strokePaint);

        // Cross arms
        float armW = dpadR * 0.52f;
        float armLen = dpadR * 0.86f;
        float corner = dp(8);
        fillPaint.setColor(Color.argb(alphaScaled(solidDeck ? 245 : 150, solidDeck), 26, 38, 56));
        canvas.drawRoundRect(dpadCx - armLen, dpadCy - armW * 0.5f,
                dpadCx + armLen, dpadCy + armW * 0.5f, corner, corner, fillPaint);
        canvas.drawRoundRect(dpadCx - armW * 0.5f, dpadCy - armLen,
                dpadCx + armW * 0.5f, dpadCy + armLen, corner, corner, fillPaint);

        // Highlight active direction arm & draw chevrons
        drawDpadArrow(canvas, SnakesNative.SCAN_UP,    dpadCx, dpadCy - dpadR * 0.58f, 0f, solidDeck);
        drawDpadArrow(canvas, SnakesNative.SCAN_DOWN,  dpadCx, dpadCy + dpadR * 0.58f, 180f, solidDeck);
        drawDpadArrow(canvas, SnakesNative.SCAN_LEFT,  dpadCx - dpadR * 0.58f, dpadCy, -90f, solidDeck);
        drawDpadArrow(canvas, SnakesNative.SCAN_RIGHT, dpadCx + dpadR * 0.58f, dpadCy, 90f, solidDeck);

        // Center hub circle
        fillPaint.setColor(Color.argb(alphaScaled(solidDeck ? 240 : 140, solidDeck), 15, 22, 34));
        canvas.drawCircle(dpadCx, dpadCy, dpadR * 0.21f, fillPaint);
    }

    private void drawDpadArrow(Canvas canvas, int scan, float cx, float cy, float deg, boolean solidDeck) {
        boolean active = (activeDpadScan == scan) || isKeyHeld(scan);
        if (active) {
            fillPaint.setColor(Color.argb(alphaScaled(110, solidDeck), 46, 232, 108));
            canvas.drawCircle(cx, cy, dpadR * 0.25f, fillPaint);
            arrowPaint.setColor(Color.argb(255, 167, 255, 202));
        } else {
            arrowPaint.setColor(Color.argb(alphaScaled(solidDeck ? 210 : 190, solidDeck), 170, 192, 218));
        }

        float sz = dpadR * 0.13f;
        canvas.save();
        canvas.translate(cx, cy);
        canvas.rotate(deg);
        arrowPath.reset();
        arrowPath.moveTo(0f, -sz);
        arrowPath.lineTo(sz * 0.92f, sz * 0.65f);
        arrowPath.lineTo(-sz * 0.92f, sz * 0.65f);
        arrowPath.close();
        canvas.drawPath(arrowPath, arrowPaint);
        canvas.restore();
    }

    private void drawCircleButton(Canvas canvas, ButtonSpec b, boolean solidDeck) {
        boolean pressed = isKeyHeld(b.scanCode);
        int r = Color.red(b.accentColor);
        int g = Color.green(b.accentColor);
        int bl = Color.blue(b.accentColor);

        if (pressed) {
            fillPaint.setColor(Color.argb(alphaScaled(185, solidDeck), r, g, bl));
            strokePaint.setColor(Color.argb(255, Math.min(255, r + 60), Math.min(255, g + 60), Math.min(255, bl + 60)));
        } else {
            fillPaint.setColor(Color.argb(alphaScaled(solidDeck ? 235 : 135, solidDeck), 22, 32, 48));
            strokePaint.setColor(Color.argb(alphaScaled(solidDeck ? 220 : 185, solidDeck), r, g, bl));
        }
        strokePaint.setStrokeWidth(dp(pressed ? 2.6f : 1.8f));
        canvas.drawCircle(b.cx, b.cy, b.radius, fillPaint);
        canvas.drawCircle(b.cx, b.cy, b.radius, strokePaint);

        textPaint.setTextSize(b.radius * (b.label.length() > 3 ? 0.36f : 0.46f));
        textPaint.setColor(pressed
                ? Color.rgb(7, 20, 14)
                : Color.argb(alphaScaled(245, solidDeck), 240, 246, 252));

        if (b.sublabel != null) {
            canvas.drawText(b.label, b.cx, b.cy + textPaint.getTextSize() * 0.14f, textPaint);
            subTextPaint.setTextSize(b.radius * 0.30f);
            subTextPaint.setColor(pressed
                    ? Color.rgb(10, 32, 20)
                    : Color.argb(alphaScaled(195, solidDeck), r, g, bl));
            canvas.drawText(b.sublabel, b.cx, b.cy + b.radius * 0.54f, subTextPaint);
        } else {
            canvas.drawText(b.label, b.cx, b.cy + textPaint.getTextSize() * 0.35f, textPaint);
        }
    }

    private void drawPillButton(Canvas canvas, ButtonSpec b, boolean pressed, boolean solidDeck, int maxAlpha) {
        float radius = b.rect.height() * 0.5f;
        int alphaBase = Math.min(maxAlpha, alphaScaled(solidDeck ? 235 : 145, solidDeck));
        if (pressed) {
            fillPaint.setColor(Color.argb(Math.min(255, alphaBase + 40), 46, 232, 108));
            strokePaint.setColor(Color.argb(255, 167, 255, 202));
        } else {
            fillPaint.setColor(Color.argb(alphaBase, 22, 32, 48));
            strokePaint.setColor(Color.argb(Math.min(maxAlpha, alphaScaled(200, solidDeck)), 76, 98, 126));
        }
        strokePaint.setStrokeWidth(dp(1.4f));
        canvas.drawRoundRect(b.rect, radius, radius, fillPaint);
        canvas.drawRoundRect(b.rect, radius, radius, strokePaint);

        textPaint.setTextSize(b.rect.height() * 0.39f);
        textPaint.setColor(pressed
                ? Color.rgb(7, 20, 14)
                : Color.argb(Math.min(maxAlpha, alphaScaled(240, solidDeck)), 220, 232, 245));
        float textY = b.rect.centerY() + textPaint.getTextSize() * 0.35f;
        canvas.drawText(b.label, b.rect.centerX(), textY, textPaint);
    }
}
