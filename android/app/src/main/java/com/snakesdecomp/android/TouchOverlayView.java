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
import android.os.Handler;
import android.os.Looper;
import android.os.SystemClock;
import android.util.SparseArray;
import android.view.HapticFeedbackConstants;
import android.view.MotionEvent;
import android.view.View;

import java.util.ArrayList;
import java.util.HashMap;
import java.util.List;
import java.util.Map;

/**
 * Clean, understated tactile multi-touch overlay for Snakes HD with three switchable gameplay
 * layouts (Classic D-Pad with optional smart wide L/R zones, Two-Thumb L/R Steer Pads, and
 * Viewport Tap/Swipe) plus optional Camera ('3'), Brake ('8'), and Hex Sharp ('2') controls.
 * Automatically restores a full 4-way D-pad while navigating menus.
 */
public final class TouchOverlayView extends View {

    public interface Listener {
        void onViewportChanged(int x, int y, int w, int h);
        void onOpenSettings();
    }

    private enum ControlId {
        DPAD,
        PAD_LEFT,
        PAD_RIGHT,
        VIEWPORT_GESTURE,
        BTN_BOOST,
        BTN_OK,
        BTN_ACT,
        BTN_CAM,
        BTN_BRAKE,
        BTN_SHARP,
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
        boolean isCircularAction;
        boolean visible = true;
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
            if (!visible) return false;
            if (isCircularAction) {
                if (radius <= 0f) return false;
                float dx = x - cx;
                float dy = y - cy;
                float r = radius + slop;
                return (dx * dx + dy * dy) <= (r * r);
            }
            if (rect.width() <= 0f || rect.height() <= 0f) return false;
            return x >= rect.left - slop && x <= rect.right + slop
                    && y >= rect.top - slop && y <= rect.bottom + slop;
        }
    }

    private static final class PointerTrack {
        ControlId target;
        int activeScan;
        int activeKey;
        float anchorX;
        float anchorY;
        int lastGestureDir;
    }

    private final Listener listener;
    private final float density;
    private final Handler uiHandler = new Handler(Looper.getMainLooper());

    private boolean controlsVisible = true;
    private int landscapeOpacityPct = 72;
    private boolean hapticsEnabled = true;

    // Controls Lab touch settings
    private String touchLayout = GamePrefs.LAYOUT_DPAD;
    private boolean smartDpad = true;
    private boolean extraButtons = true;
    private int steerMode = GamePrefs.STEER_RELATIVE;
    private boolean touchMirror = false;
    private int touchScalePct = 100;

    // Live native runtime flags polled every 80ms so menus & gameplay adapt immediately
    private boolean inGameplay = false;
    private boolean isHexArena = false;
    private boolean inMenu     = false;
    private String lastEffectiveLayout = GamePrefs.LAYOUT_DPAD;

    private int insetLeft = 0, insetTop = 0, insetRight = 0, insetBottom = 0;
    private boolean isPortrait = false;
    private float deckTopY = 0f;

    // D-pad geometry
    private float dpadCx = 0f, dpadCy = 0f, dpadR = 0f;
    private int activeDpadScan = 0;

    // Two-thumb L/R Steer Pad geometry
    private final RectF padLeftRect = new RectF();
    private final RectF padRightRect = new RectF();
    private boolean splitPadsVisible = false;

    // Viewport tap/swipe gesture visual feedback
    private int gestureFlashScan = 0;
    private long gestureFlashUntilMs = 0L;
    private final Map<Integer, Runnable> pendingPulseReleases = new HashMap<>();

    // Cached viewport rect sent to native
    private int lastVpX = -1, lastVpY = -1, lastVpW = -1, lastVpH = -1;

    private final List<ButtonSpec> buttons = new ArrayList<>();
    private final ButtonSpec btnBoost;
    private final ButtonSpec btnOk;
    private final ButtonSpec btnAct;
    private final ButtonSpec btnCam;
    private final ButtonSpec btnBrake;
    private final ButtonSpec btnSharp;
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
    private final Path polyPath = new Path();
    private final RectF tmpRect = new RectF();

    private final Runnable runtimePollTask = new Runnable() {
        @Override
        public void run() {
            pollNativeRuntimeFlags();
            if (isAttachedToWindow()) {
                uiHandler.postDelayed(this, 80L);
            }
        }
    };

    private final Runnable flashClearTask = () -> {
        if (SystemClock.uptimeMillis() >= gestureFlashUntilMs) {
            gestureFlashScan = 0;
            invalidate();
        }
    };

    public TouchOverlayView(Context context, Listener listener) {
        super(context);
        this.listener = listener;
        this.density = context.getResources().getDisplayMetrics().density;

        // Exact Snakes CRenderer3D palette: Profile-B crimson (#771111/#FFBBBB),
        // Profile-A cobalt (#110066/#AAAAFF), and emerald pickup crystal (#0C4628/#66FFAA)
        btnBoost = new ButtonSpec(ControlId.BTN_BOOST, "BOOST", "5",
                SnakesNative.SCAN_BOOST, SnakesNative.KEY_BOOST, true,
                SnakesUi.CRIMSON_RIM, SnakesUi.CRIMSON_FILL);
        btnOk = new ButtonSpec(ControlId.BTN_OK, "OK", null,
                SnakesNative.SCAN_SELECT, SnakesNative.KEY_SELECT, true,
                SnakesUi.HEX_OUTLINE_ACTIVE, SnakesUi.HEX_FILL);
        btnAct = new ButtonSpec(ControlId.BTN_ACT, "ITEM", "7",
                SnakesNative.SCAN_SECONDARY, SnakesNative.KEY_SECONDARY, true,
                SnakesUi.ACCENT_GREEN, Color.rgb(12, 70, 40));

        btnCam = new ButtonSpec(ControlId.BTN_CAM, "Cam", null,
                SnakesNative.SCAN_CAMERA, SnakesNative.KEY_CAMERA, false,
                SnakesUi.HEX_OUTLINE_ACTIVE, SnakesUi.HEX_FILL);
        btnBrake = new ButtonSpec(ControlId.BTN_BRAKE, "Brk", null,
                SnakesNative.SCAN_BRAKE, SnakesNative.KEY_BRAKE, false,
                SnakesUi.CRIMSON_RIM, Color.rgb(74, 18, 28));
        btnSharp = new ButtonSpec(ControlId.BTN_SHARP, "HEX", "2",
                SnakesNative.SCAN_SHARP, SnakesNative.KEY_SHARP, true,
                SnakesUi.ACCENT_CYAN, SnakesUi.HEX_FILL);

        btnSoftL = new ButtonSpec(ControlId.BTN_SOFT_L, "Menu", null,
                SnakesNative.SCAN_SOFT_L, SnakesNative.KEY_SOFT_L, false,
                SnakesUi.HEX_OUTLINE_ACTIVE, SnakesUi.HEX_FILL);
        btnSoftR = new ButtonSpec(ControlId.BTN_SOFT_R, "Pause", null,
                SnakesNative.SCAN_SOFT_R, SnakesNative.KEY_SOFT_R, false,
                SnakesUi.HEX_OUTLINE_ACTIVE, SnakesUi.HEX_FILL);
        btnSettings = new ButtonSpec(ControlId.BTN_SETTINGS, "", null,
                0, 0, false,
                SnakesUi.HEX_OUTLINE_ACTIVE, SnakesUi.HEX_FILL);

        buttons.add(btnBoost);
        buttons.add(btnOk);
        buttons.add(btnAct);
        buttons.add(btnSharp);
        buttons.add(btnCam);
        buttons.add(btnBrake);
        buttons.add(btnSoftL);
        buttons.add(btnSoftR);
        buttons.add(btnSettings);

        deckBgPaint.setStyle(Paint.Style.FILL);
        deckBgPaint.setColor(SnakesUi.BG_BLACK);

        hairlinePaint.setStyle(Paint.Style.STROKE);
        hairlinePaint.setStrokeWidth(dp(1.0f));

        fillPaint.setStyle(Paint.Style.FILL);
        strokePaint.setStyle(Paint.Style.STROKE);
        strokePaint.setStrokeJoin(Paint.Join.MITER);

        iconPaint.setStyle(Paint.Style.STROKE);
        iconPaint.setStrokeCap(Paint.Cap.ROUND);
        iconPaint.setStrokeJoin(Paint.Join.ROUND);

        textPaint.setTypeface(SnakesUi.boldTypeface());
        textPaint.setTextAlign(Paint.Align.CENTER);
        textPaint.setLetterSpacing(0.03f);

        subTextPaint.setTypeface(SnakesUi.mediumTypeface());
        subTextPaint.setTextAlign(Paint.Align.CENTER);

        setWillNotDraw(false);
        setClickable(false);
        setFocusable(false);
    }

    @Override
    protected void onAttachedToWindow() {
        super.onAttachedToWindow();
        uiHandler.removeCallbacks(runtimePollTask);
        uiHandler.post(runtimePollTask);
    }

    @Override
    protected void onDetachedFromWindow() {
        uiHandler.removeCallbacks(runtimePollTask);
        uiHandler.removeCallbacks(flashClearTask);
        cancelAllPulseReleases();
        super.onDetachedFromWindow();
    }

    private void pollNativeRuntimeFlags() {
        int flags;
        try {
            flags = SnakesNative.nativeGetRuntimeFlags();
        } catch (UnsatisfiedLinkError ignored) {
            return;
        }
        boolean nowPlay = (flags & SnakesNative.RT_FLAG_IN_GAMEPLAY) != 0;
        boolean nowHex  = (flags & SnakesNative.RT_FLAG_HEX_ARENA) != 0;
        boolean nowMenu = (flags & SnakesNative.RT_FLAG_IN_MENU) != 0;
        if (nowPlay != inGameplay || nowHex != isHexArena || nowMenu != inMenu) {
            boolean modeChanged = (nowMenu != inMenu) || (nowPlay != inGameplay);
            inGameplay = nowPlay;
            isHexArena = nowHex;
            inMenu     = nowMenu;
            String eff = effectiveLayout();
            if (modeChanged || !eff.equals(lastEffectiveLayout)) {
                lastEffectiveLayout = eff;
                releaseAllTrackedKeys();
            }
            recomputeLayout(getWidth(), getHeight());
            invalidate();
        }
    }

    /** In Landscape while in any menu or non-gameplay screen, hide gameplay deck so direct touch works cleanly. */
    private boolean isLandscapeDirectMenuTouch() {
        return !isPortrait && (inMenu || !inGameplay);
    }

    private String effectiveLayout() {
        if (!inGameplay || inMenu) {
            return GamePrefs.LAYOUT_DPAD;
        }
        if (GamePrefs.LAYOUT_SPLIT.equals(touchLayout) && steerMode == GamePrefs.STEER_4WAY_FIXED) {
            return GamePrefs.LAYOUT_DPAD;
        }
        return touchLayout;
    }

    private boolean isSmartWideDpadActive() {
        return smartDpad && inGameplay && !inMenu && steerMode == GamePrefs.STEER_RELATIVE
                && GamePrefs.LAYOUT_DPAD.equals(effectiveLayout());
    }

    private float dp(float v) {
        return v * density;
    }

    public void applyPrefs(boolean visible, int opacityPct, boolean haptics,
                           String layout, boolean smartDpad, boolean extraButtons, int steerMode,
                           boolean mirror, int scalePct) {
        String safeLayout = (GamePrefs.LAYOUT_SPLIT.equals(layout) || GamePrefs.LAYOUT_SWIPE.equals(layout))
                ? layout : GamePrefs.LAYOUT_DPAD;
        int safeScale = Math.max(80, Math.min(125, scalePct));
        boolean changed = (this.controlsVisible != visible)
                || (this.landscapeOpacityPct != opacityPct)
                || (this.hapticsEnabled != haptics)
                || !safeLayout.equals(this.touchLayout)
                || (this.smartDpad != smartDpad)
                || (this.extraButtons != extraButtons)
                || (this.steerMode != steerMode)
                || (this.touchMirror != mirror)
                || (this.touchScalePct != safeScale);
        boolean layoutSwitched = !safeLayout.equals(this.touchLayout)
                || (this.controlsVisible != visible)
                || (this.touchMirror != mirror);
        this.controlsVisible = visible;
        this.landscapeOpacityPct = Math.max(30, Math.min(100, opacityPct));
        this.hapticsEnabled = haptics;
        this.touchLayout = safeLayout;
        this.smartDpad = smartDpad;
        this.extraButtons = extraButtons;
        this.steerMode = steerMode;
        this.touchMirror = mirror;
        this.touchScalePct = safeScale;
        if (!visible || layoutSwitched) {
            releaseAllTrackedKeys();
        }
        lastEffectiveLayout = effectiveLayout();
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

    private void cancelAllPulseReleases() {
        for (Runnable r : pendingPulseReleases.values()) {
            uiHandler.removeCallbacks(r);
        }
        pendingPulseReleases.clear();
    }

    public void releaseAllTrackedKeys() {
        cancelAllPulseReleases();
        pointers.clear();
        activeDpadScan = 0;
        if (!keyRefCounts.isEmpty()) {
            keyRefCounts.clear();
            try {
                SnakesNative.nativeReleaseAllKeys();
            } catch (UnsatisfiedLinkError ignored) {
            }
        }
        invalidate();
    }

    @Override
    protected void onSizeChanged(int w, int h, int oldw, int oldh) {
        super.onSizeChanged(w, h, oldw, oldh);
        releaseAllTrackedKeys();
        recomputeLayout(w, h);
    }

    public void forceResyncLayout() {
        lastVpX = -1;
        lastVpY = -1;
        lastVpW = -1;
        lastVpH = -1;
        int w = getWidth();
        int h = getHeight();
        if (w > 0 && h > 0) {
            recomputeLayout(w, h);
            invalidate();
        }
    }

    private void recomputeLayout(int w, int h) {
        if (w <= 0 || h <= 0) return;

        isPortrait = (h > w);
        String eff = effectiveLayout();
        boolean showExtras = controlsVisible && extraButtons && inGameplay;
        boolean showHex    = showExtras && isHexArena;

        // Reset visibility defaults
        dpadR = 0f;
        splitPadsVisible = false;
        btnBoost.visible = false;
        btnOk.visible = false;
        btnAct.visible = false;
        btnCam.visible = false;
        btnBrake.visible = false;
        btnSharp.visible = false;
        btnSoftL.visible = false;
        btnSoftR.visible = false;
        btnSettings.visible = true;

        int vpX = 0, vpY = 0, vpW = 0, vpH = 0;

        if (isPortrait) {
            if (controlsVisible) {
                float availTop = insetTop + dp(6);
                float usableH = h - availTop - insetBottom;
                boolean compactDock = GamePrefs.LAYOUT_SWIPE.equals(eff);

                float deckH;
                if (compactDock) {
                    deckH = Math.max(dp(116), Math.min(dp(146), usableH * 0.21f));
                } else {
                    deckH = Math.max(dp(244), Math.min(dp(330), usableH * 0.42f));
                    float minGameH = Math.min(w * (208f / 176f) * 0.72f, usableH * 0.51f);
                    if (usableH - deckH < minGameH) {
                        deckH = Math.max(dp(208), usableH - minGameH);
                    }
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

                // Top utility strip inside deck
                float padX = Math.max(dp(14), Math.max(insetLeft, insetRight) + dp(8));
                float pillH = dp(30);
                float pillY = deckTopY + dp(12);
                float stripW = Math.max(dp(200), w - padX * 2f);

                btnSoftL.visible = true;
                btnSoftR.visible = true;
                btnSettings.visible = true;

                if (showExtras) {
                    btnCam.visible = true;
                    btnBrake.visible = true;
                    float gapU = dp(6);
                    float gearW = dp(38);
                    float rem = stripW - gearW - gapU * 4f;
                    float menuW = Math.max(dp(50), rem * 0.255f);
                    float pauseW = Math.max(dp(58), rem * 0.285f);
                    float extraW = Math.max(dp(44), (rem - menuW - pauseW) * 0.5f);

                    float x0 = padX;
                    btnSoftL.rect.set(x0, pillY, x0 + menuW, pillY + pillH);
                    x0 += menuW + gapU;
                    btnCam.rect.set(x0, pillY, x0 + extraW, pillY + pillH);
                    x0 += extraW + gapU;
                    btnSettings.rect.set(x0, pillY, x0 + gearW, pillY + pillH);
                    x0 += gearW + gapU;
                    btnBrake.rect.set(x0, pillY, x0 + extraW, pillY + pillH);
                    x0 += extraW + gapU;
                    btnSoftR.rect.set(x0, pillY, x0 + pauseW, pillY + pillH);
                } else {
                    float softW = Math.min(dp(92), stripW * 0.29f);
                    float gearW = dp(40);
                    btnSoftL.rect.set(padX, pillY, padX + softW, pillY + pillH);
                    btnSoftR.rect.set(w - padX - softW, pillY, w - padX, pillY + pillH);
                    btnSettings.rect.set((w - gearW) * 0.5f, pillY, (w + gearW) * 0.5f, pillY + pillH);
                }

                float mainTop = pillY + pillH + dp(10);
                float mainBottom = h - insetBottom - dp(12);
                float mainAvailH = Math.max(dp(48), mainBottom - mainTop);

                if (GamePrefs.LAYOUT_SWIPE.equals(eff)) {
                    // Sleek single action dock below the enlarged gesture viewport
                    float actH = Math.min(dp(46), mainAvailH);
                    float actY = mainTop + (mainAvailH - actH) * 0.5f;
                    float gapA = dp(10);
                    btnAct.isCircularAction = false;
                    btnBoost.isCircularAction = false;
                    btnAct.visible = true;
                    btnBoost.visible = true;

                    if (showHex) {
                        btnSharp.isCircularAction = false;
                        btnSharp.visible = true;
                        float hexW = dp(64);
                        float sideW = (stripW - hexW - gapA * 2f) * 0.5f;
                        btnAct.rect.set(padX, actY, padX + sideW, actY + actH);
                        btnSharp.rect.set(padX + sideW + gapA, actY, padX + sideW + gapA + hexW, actY + actH);
                        btnBoost.rect.set(w - padX - sideW, actY, w - padX, actY + actH);
                    } else {
                        float sideW = (stripW - gapA) * 0.5f;
                        btnAct.rect.set(padX, actY, padX + sideW, actY + actH);
                        btnBoost.rect.set(padX + sideW + gapA, actY, w - padX, actY + actH);
                    }
                } else if (GamePrefs.LAYOUT_SPLIT.equals(eff)) {
                    // Compact action bar on top, two huge tactile Left / Right steer pads below
                    float actH = dp(38);
                    float gapA = dp(10);
                    btnAct.isCircularAction = false;
                    btnBoost.isCircularAction = false;
                    btnAct.visible = true;
                    btnBoost.visible = true;

                    if (showHex) {
                        btnSharp.isCircularAction = false;
                        btnSharp.visible = true;
                        float hexW = dp(62);
                        float sideW = (stripW - hexW - gapA * 2f) * 0.5f;
                        btnAct.rect.set(padX, mainTop, padX + sideW, mainTop + actH);
                        btnSharp.rect.set(padX + sideW + gapA, mainTop, padX + sideW + gapA + hexW, mainTop + actH);
                        btnBoost.rect.set(w - padX - sideW, mainTop, w - padX, mainTop + actH);
                    } else {
                        float sideW = (stripW - gapA) * 0.5f;
                        btnAct.rect.set(padX, mainTop, padX + sideW, mainTop + actH);
                        btnBoost.rect.set(padX + sideW + gapA, mainTop, w - padX, mainTop + actH);
                    }

                    float padTop = mainTop + actH + dp(12);
                    float padGap = dp(12);
                    float padW = (stripW - padGap) * 0.5f;
                    padLeftRect.set(padX, padTop, padX + padW, mainBottom);
                    padRightRect.set(padX + padW + padGap, padTop, w - padX, mainBottom);
                    splitPadsVisible = true;
                } else {
                    // Classic circular D-pad + circular action cluster
                    float scale = touchScalePct / 100f;
                    float mainCy = (mainTop + mainBottom) * 0.5f;
                    dpadR = Math.min(dp(72) * scale, Math.min(mainAvailH * 0.48f, w * 0.235f));
                    dpadCx = padX + dpadR + dp(6);
                    dpadCy = mainCy;

                    float boostR = Math.min(dp(36) * scale, Math.min(dpadR * 0.52f, mainAvailH * 0.26f));
                    float okR    = Math.min(dp(29) * scale, Math.min(dpadR * 0.42f, mainAvailH * 0.22f));
                    float actR   = Math.min(dp(26) * scale, Math.min(dpadR * 0.38f, mainAvailH * 0.20f));
                    float gap    = dp(12) * Math.min(1.1f, scale);

                    btnBoost.isCircularAction = true;
                    btnOk.isCircularAction = true;
                    btnAct.isCircularAction = true;
                    btnBoost.visible = true;
                    btnOk.visible = true;
                    btnAct.visible = true;

                    float rightAnchorX = w - padX - boostR - dp(4);
                    btnBoost.cx = rightAnchorX;
                    btnBoost.cy = Math.min(mainBottom - boostR, mainCy + boostR * 0.50f);
                    btnBoost.radius = boostR;

                    float okDist = boostR + okR + gap;
                    btnOk.cx = btnBoost.cx - okDist * 0.90f;
                    btnOk.cy = btnBoost.cy - okDist * 0.44f;
                    btnOk.radius = okR;

                    float actDist = boostR + actR + gap;
                    btnAct.cx = btnBoost.cx - dp(4);
                    btnAct.cy = Math.max(mainTop + actR, btnBoost.cy - actDist);
                    btnAct.radius = actR;

                    if (showHex) {
                        btnSharp.isCircularAction = true;
                        btnSharp.visible = true;
                        float hexR = Math.min(dp(21) * scale, dpadR * 0.32f);
                        btnSharp.cx = btnOk.cx;
                        btnSharp.cy = Math.min(mainBottom - hexR, btnOk.cy + okR + hexR + dp(10));
                        btnSharp.radius = hexR;
                    }
                }
            } else {
                deckTopY = h;
                float gearW = dp(40);
                float gearH = dp(28);
                float right = w - insetRight - dp(12);
                float top = insetTop + dp(10);
                btnSettings.rect.set(right - gearW, top, right, top + gearH);
            }
        } else {
            // Landscape: edge-to-edge widescreen 3D viewport
            deckTopY = h;
            float leftEdge = insetLeft + dp(18);
            float rightEdge = w - insetRight - dp(18);
            float topEdge = insetTop + dp(12);
            float bottomEdge = h - insetBottom - dp(16);
            float scale = touchScalePct / 100f;

            if (controlsVisible && !isLandscapeDirectMenuTouch()) {
                float pillH = dp(30);
                float softW = dp(78);
                float gearW = dp(40);
                float extraW = dp(56);

                btnSoftL.visible = true;
                btnSoftR.visible = true;
                btnSettings.visible = true;

                btnSoftL.rect.set(leftEdge, topEdge, leftEdge + softW, topEdge + pillH);
                btnSettings.rect.set(leftEdge + softW + dp(8), topEdge,
                        leftEdge + softW + dp(8) + gearW, topEdge + pillH);
                if (showExtras) {
                    btnCam.visible = true;
                    float camL = leftEdge + softW + dp(8) + gearW + dp(8);
                    btnCam.rect.set(camL, topEdge, camL + extraW, topEdge + pillH);

                    btnBrake.visible = true;
                    float brkR = rightEdge - softW - dp(8);
                    btnBrake.rect.set(brkR - extraW, topEdge, brkR, topEdge + pillH);
                }
                btnSoftR.rect.set(rightEdge - softW, topEdge, rightEdge, topEdge + pillH);

                if (GamePrefs.LAYOUT_SWIPE.equals(eff)) {
                    // Minimal translucent corner Boost & Item buttons, center screen wide open for swipe/tap
                    float boostR = Math.min(dp(34) * scale, h * 0.13f);
                    float actR   = Math.min(dp(27) * scale, h * 0.105f);
                    btnBoost.isCircularAction = true;
                    btnAct.isCircularAction = true;
                    btnBoost.visible = true;
                    btnAct.visible = true;

                    btnAct.cx = leftEdge + actR + dp(4);
                    btnAct.cy = bottomEdge - actR - dp(4);
                    btnAct.radius = actR;

                    btnBoost.cx = rightEdge - boostR - dp(4);
                    btnBoost.cy = bottomEdge - boostR - dp(4);
                    btnBoost.radius = boostR;

                    if (showHex) {
                        btnSharp.isCircularAction = true;
                        btnSharp.visible = true;
                        float hexR = Math.min(dp(22) * scale, h * 0.088f);
                        btnSharp.cx = btnAct.cx + actR + hexR + dp(12);
                        btnSharp.cy = bottomEdge - hexR - dp(6);
                        btnSharp.radius = hexR;
                    }
                } else if (GamePrefs.LAYOUT_SPLIT.equals(eff)) {
                    // Large two-thumb translucent L/R steer pads on bottom-left & bottom-right
                    float padW = Math.min(dp(126) * scale, w * 0.21f);
                    float padH = Math.min(dp(92) * scale, h * 0.33f);
                    padLeftRect.set(leftEdge, bottomEdge - padH, leftEdge + padW, bottomEdge);
                    padRightRect.set(rightEdge - padW, bottomEdge - padH, rightEdge, bottomEdge);
                    splitPadsVisible = true;

                    float actR   = Math.min(dp(26) * scale, h * 0.10f);
                    float boostR = Math.min(dp(32) * scale, h * 0.12f);
                    btnAct.isCircularAction = true;
                    btnBoost.isCircularAction = true;
                    btnAct.visible = true;
                    btnBoost.visible = true;

                    btnAct.cx = padLeftRect.left + actR + dp(6);
                    btnAct.cy = padLeftRect.top - actR - dp(12);
                    btnAct.radius = actR;

                    btnBoost.cx = padRightRect.right - boostR - dp(6);
                    btnBoost.cy = padRightRect.top - boostR - dp(12);
                    btnBoost.radius = boostR;

                    if (showHex) {
                        btnSharp.isCircularAction = true;
                        btnSharp.visible = true;
                        float hexR = Math.min(dp(21) * scale, h * 0.084f);
                        btnSharp.cx = btnAct.cx + actR + hexR + dp(10);
                        btnSharp.cy = btnAct.cy + dp(2);
                        btnSharp.radius = hexR;
                    }
                } else {
                    // Classic D-pad + hexagonal action cluster
                    dpadR = Math.min(dp(66) * scale, Math.min(h * 0.26f, w * 0.135f));
                    dpadCx = leftEdge + dpadR + dp(4);
                    dpadCy = bottomEdge - dpadR - dp(4);

                    float boostR = Math.min(dp(34) * scale, dpadR * 0.53f);
                    float okR    = Math.min(dp(27) * scale, dpadR * 0.42f);
                    float actR   = Math.min(dp(24) * scale, dpadR * 0.38f);
                    float gap    = dp(12) * Math.min(1.1f, scale);

                    btnBoost.isCircularAction = true;
                    btnOk.isCircularAction = true;
                    btnAct.isCircularAction = true;
                    btnBoost.visible = true;
                    btnOk.visible = true;
                    btnAct.visible = true;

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

                    if (showHex) {
                        btnSharp.isCircularAction = true;
                        btnSharp.visible = true;
                        float hexR = Math.min(dp(21) * scale, dpadR * 0.33f);
                        btnSharp.cx = btnOk.cx - okR - hexR - dp(8);
                        btnSharp.cy = bottomEdge - hexR - dp(4);
                        btnSharp.radius = hexR;
                    }
                }
            } else {
                float gearW = dp(40);
                float gearH = dp(28);
                btnSettings.rect.set(rightEdge - gearW, topEdge, rightEdge, topEdge + gearH);
            }
        }

        // Left-handed / mirrored deck transform (swaps D-pad & action clusters around safe midpoint;
        // keeps L/R steer pads on their natural left/right thumbs!)
        if (controlsVisible && touchMirror) {
            float midX = (insetLeft + (w - insetRight)) * 0.5f;
            if (dpadR > 0f) {
                dpadCx = 2f * midX - dpadCx;
            }
            ButtonSpec[] toMirror = { btnBoost, btnOk, btnAct, btnSharp };
            for (ButtonSpec b : toMirror) {
                if (!b.visible) continue;
                if (b.isCircularAction) {
                    b.cx = 2f * midX - b.cx;
                } else {
                    float oldL = b.rect.left;
                    float oldR = b.rect.right;
                    b.rect.left  = 2f * midX - oldR;
                    b.rect.right = 2f * midX - oldL;
                }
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
            try {
                SnakesNative.nativeSendKey(scan, key, true);
            } catch (UnsatisfiedLinkError ignored) {
            }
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
            try {
                SnakesNative.nativeSendKey(scan, key, false);
            } catch (UnsatisfiedLinkError ignored) {
            }
        } else {
            keyRefCounts.put(scan, cur - 1);
        }
    }

    /**
     * Send a crisp synthetic tap pulse (held 55ms so even Original 21.3Hz mode without tap-latch
     * catches it, while immediately re-triggering if another pulse arrives on the same direction).
     */
    private void fireGesturePulse(int scan, int key) {
        Runnable prev = pendingPulseReleases.remove(scan);
        if (prev != null) {
            uiHandler.removeCallbacks(prev);
            releaseKey(scan, key);
        }
        pressKey(scan, key);
        Runnable rel = () -> {
            pendingPulseReleases.remove(scan);
            releaseKey(scan, key);
            invalidate();
        };
        pendingPulseReleases.put(scan, rel);
        uiHandler.postDelayed(rel, 55L);

        gestureFlashScan = scan;
        gestureFlashUntilMs = SystemClock.uptimeMillis() + 150L;
        uiHandler.removeCallbacks(flashClearTask);
        uiHandler.postDelayed(flashClearTask, 155L);
        invalidate();
    }

    private boolean isKeyHeld(int scan) {
        Integer cur = keyRefCounts.get(scan);
        return cur != null && cur > 0;
    }

    private int computeDpadDir(float x, float y, int[] outKey) {
        float dx = x - dpadCx;
        float dy = y - dpadCy;
        float distSq = dx * dx + dy * dy;
        boolean wideLR = isSmartWideDpadActive();
        float dead = dpadR * (wideLR ? 0.12f : 0.22f);
        if (distSq < dead * dead) {
            outKey[0] = 0;
            return 0;
        }
        // In Smart Gameplay Relative mode, widen Left/Right sectors from +/-45 deg to +/-68 deg
        float horizontalBias = wideLR ? 2.45f : 1.0f;
        if (Math.abs(dx) * horizontalBias >= Math.abs(dy)) {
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

    private boolean hitRectSlop(RectF r, float x, float y, float slop) {
        return x >= r.left - slop && x <= r.right + slop
                && y >= r.top - slop && y <= r.bottom + slop;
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

                if ((inMenu || !inGameplay) && isPortrait && y < deckTopY) {
                    return false;
                }

                if (!controlsVisible || isLandscapeDirectMenuTouch()) {
                    return false;
                }

                // 1. Check circular/pill action buttons first (so Swipe/Tap buttons never misfire as viewport gestures)
                float slop = dp(8);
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

                // 2. Check Two-Thumb L/R Steer Pads
                if (splitPadsVisible) {
                    if (hitRectSlop(padLeftRect, x, y, dp(6))) {
                        PointerTrack tr = new PointerTrack();
                        tr.target = ControlId.PAD_LEFT;
                        tr.activeScan = SnakesNative.SCAN_LEFT;
                        tr.activeKey = SnakesNative.KEY_LEFT;
                        pointers.put(pid, tr);
                        pressKey(tr.activeScan, tr.activeKey);
                        invalidate();
                        return true;
                    }
                    if (hitRectSlop(padRightRect, x, y, dp(6))) {
                        PointerTrack tr = new PointerTrack();
                        tr.target = ControlId.PAD_RIGHT;
                        tr.activeScan = SnakesNative.SCAN_RIGHT;
                        tr.activeKey = SnakesNative.KEY_RIGHT;
                        pointers.put(pid, tr);
                        pressKey(tr.activeScan, tr.activeKey);
                        invalidate();
                        return true;
                    }
                }

                // 3. Check Classic D-Pad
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

                // 4. Viewport Tap / Swipe gestures (when active in gameplay)
                if (GamePrefs.LAYOUT_SWIPE.equals(effectiveLayout()) && (!isPortrait || y < deckTopY)) {
                    PointerTrack tr = new PointerTrack();
                    tr.target = ControlId.VIEWPORT_GESTURE;
                    tr.anchorX = x;
                    tr.anchorY = y;
                    tr.lastGestureDir = 0;
                    pointers.put(pid, tr);

                    if (steerMode == GamePrefs.STEER_RELATIVE) {
                        // Instant 0ms tap-left / tap-right steering on viewport halves
                        if (x < getWidth() * 0.5f) {
                            tr.lastGestureDir = SnakesNative.SCAN_LEFT;
                            fireGesturePulse(SnakesNative.SCAN_LEFT, SnakesNative.KEY_LEFT);
                        } else {
                            tr.lastGestureDir = SnakesNative.SCAN_RIGHT;
                            fireGesturePulse(SnakesNative.SCAN_RIGHT, SnakesNative.KEY_RIGHT);
                        }
                    }
                    return true;
                }

                return isPortrait && y >= deckTopY;
            }

            case MotionEvent.ACTION_MOVE: {
                boolean dirty = false;
                int count = event.getPointerCount();
                float swipeThresh = dp(steerMode == GamePrefs.STEER_RELATIVE ? 28f : 22f);

                for (int i = 0; i < count; i++) {
                    int id = event.getPointerId(i);
                    PointerTrack tr = pointers.get(id);
                    if (tr == null) continue;

                    if (tr.target == ControlId.DPAD) {
                        int[] keyOut = new int[1];
                        int newScan = computeDpadDir(event.getX(i), event.getY(i), keyOut);
                        if (newScan != tr.activeScan) {
                            if (tr.activeScan != 0) releaseKey(tr.activeScan, tr.activeKey);
                            tr.activeScan = newScan;
                            tr.activeKey = keyOut[0];
                            if (newScan != 0) pressKey(newScan, keyOut[0]);
                            dirty = true;
                        }
                    } else if (tr.target == ControlId.VIEWPORT_GESTURE) {
                        float x = event.getX(i);
                        float y = event.getY(i);
                        float dx = x - tr.anchorX;
                        float dy = y - tr.anchorY;
                        if (steerMode == GamePrefs.STEER_RELATIVE) {
                            if (Math.abs(dx) >= swipeThresh && Math.abs(dx) >= Math.abs(dy)) {
                                int scan = (dx < 0f) ? SnakesNative.SCAN_LEFT : SnakesNative.SCAN_RIGHT;
                                int key  = (dx < 0f) ? SnakesNative.KEY_LEFT  : SnakesNative.KEY_RIGHT;
                                // Allow quick chained drag-swipes (e.g. tap-left then flick-right)
                                if (scan != tr.lastGestureDir || Math.abs(dx) >= swipeThresh * 1.45f) {
                                    tr.lastGestureDir = scan;
                                    tr.anchorX = x;
                                    tr.anchorY = y;
                                    fireGesturePulse(scan, key);
                                }
                            }
                        } else {
                            // 4-Way directional fluid swipe (chains seamlessly without lifting!)
                            float distSq = dx * dx + dy * dy;
                            if (distSq >= swipeThresh * swipeThresh) {
                                int scan, key;
                                if (Math.abs(dx) >= Math.abs(dy)) {
                                    scan = (dx < 0f) ? SnakesNative.SCAN_LEFT : SnakesNative.SCAN_RIGHT;
                                    key  = (dx < 0f) ? SnakesNative.KEY_LEFT  : SnakesNative.KEY_RIGHT;
                                } else {
                                    scan = (dy < 0f) ? SnakesNative.SCAN_UP   : SnakesNative.SCAN_DOWN;
                                    key  = (dy < 0f) ? SnakesNative.KEY_UP    : SnakesNative.KEY_DOWN;
                                }
                                tr.anchorX = x;
                                tr.anchorY = y;
                                if (scan != tr.lastGestureDir || steerMode == GamePrefs.STEER_4WAY_CHASE) {
                                    tr.lastGestureDir = scan;
                                    fireGesturePulse(scan, key);
                                }
                            }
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

        if (!controlsVisible || isLandscapeDirectMenuTouch()) {
            drawPillButton(canvas, btnSettings, isPointerOn(ControlId.BTN_SETTINGS), false, 145);
            return;
        }

        boolean solidDeck = isPortrait;
        if (isPortrait) {
            // Pitch-black seamless deck matching Snakes' native #000000 viewport
            canvas.drawRect(0f, deckTopY, w, h, deckBgPaint);

            // Subtle Snakes horizontal cobalt rail separating game screen from touch deck
            fillPaint.setColor(SnakesUi.HEX_FILL);
            canvas.drawRect(0f, deckTopY, w, deckTopY + dp(2.5f), fillPaint);
            hairlinePaint.setColor(SnakesUi.HEX_OUTLINE_SUBTLE);
            canvas.drawLine(0f, deckTopY, w, deckTopY, hairlinePaint);

            // Authentic edge-to-edge Snakes horizontal rail threading through the utility strip
            if (btnSettings.visible && btnSettings.rect.height() > 0f) {
                float railCy = btnSettings.rect.centerY();
                float railHalf = dp(2.2f);
                fillPaint.setColor(SnakesUi.HEX_FILL);
                canvas.drawRect(0f, railCy - railHalf, w, railCy + railHalf, fillPaint);
            }
        }

        if (GamePrefs.LAYOUT_SWIPE.equals(effectiveLayout())) {
            drawViewportGestureHints(canvas, w, h);
        }

        if (dpadR > 0f) {
            drawDpad(canvas, solidDeck);
        }
        if (splitPadsVisible) {
            drawSteerPad(canvas, padLeftRect, true, isPointerOn(ControlId.PAD_LEFT) || isKeyHeld(SnakesNative.SCAN_LEFT), solidDeck);
            drawSteerPad(canvas, padRightRect, false, isPointerOn(ControlId.PAD_RIGHT) || isKeyHeld(SnakesNative.SCAN_RIGHT), solidDeck);
        }

        for (ButtonSpec b : buttons) {
            if (!b.visible) continue;
            if (b.isCircularAction) {
                drawActionButton(canvas, b, solidDeck);
            } else if (b.id == ControlId.BTN_BOOST || b.id == ControlId.BTN_ACT || b.id == ControlId.BTN_SHARP) {
                drawWideActionPill(canvas, b, isKeyHeld(b.scanCode), solidDeck);
            } else if (b.id == ControlId.BTN_SETTINGS) {
                drawPillButton(canvas, b, isPointerOn(ControlId.BTN_SETTINGS), solidDeck, 255);
            } else {
                drawPillButton(canvas, b, isKeyHeld(b.scanCode), solidDeck, 255);
            }
        }
    }

    private void buildChamferRectPath(Path out, RectF r, float chamfer) {
        float c = Math.min(chamfer, Math.min(r.width() * 0.28f, r.height() * 0.28f));
        out.reset();
        out.moveTo(r.left + c, r.top);
        out.lineTo(r.right - c, r.top);
        out.lineTo(r.right, r.top + c);
        out.lineTo(r.right, r.bottom - c);
        out.lineTo(r.right - c, r.bottom);
        out.lineTo(r.left + c, r.bottom);
        out.lineTo(r.left, r.bottom - c);
        out.lineTo(r.left, r.top + c);
        out.close();
    }

    private void buildRegularPolyPath(Path out, float cx, float cy, float radius, int sides, float startDeg) {
        out.reset();
        for (int i = 0; i < sides; i++) {
            double rad = Math.toRadians(startDeg + (360.0 / sides) * i);
            float px = cx + (float) (Math.cos(rad) * radius);
            float py = cy + (float) (Math.sin(rad) * radius);
            if (i == 0) out.moveTo(px, py);
            else        out.lineTo(px, py);
        }
        out.close();
    }

    private static int blendPressFlash(int baseFill, int alpha) {
        // Mirrors Snakes' lerp_rgb444_white(bg_col, fade) click flash
        int r = Math.min(255, (Color.red(baseFill) + 170) / 2);
        int g = Math.min(255, (Color.green(baseFill) + 170) / 2);
        int b = Math.min(255, (Color.blue(baseFill) + 235) / 2);
        return Color.argb(alpha, r, g, b);
    }

    private void drawViewportGestureHints(Canvas canvas, int w, int h) {
        float vpH = isPortrait ? deckTopY : h;
        if (vpH <= dp(40)) return;

        boolean flashActive = (gestureFlashScan != 0 && SystemClock.uptimeMillis() < gestureFlashUntilMs);
        float edgeY = vpH * 0.5f;
        float margin = Math.max(dp(14), Math.max(insetLeft, insetRight) + dp(10));

        if (steerMode == GamePrefs.STEER_RELATIVE) {
            boolean flashL = flashActive && gestureFlashScan == SnakesNative.SCAN_LEFT;
            boolean flashR = flashActive && gestureFlashScan == SnakesNative.SCAN_RIGHT;

            if (flashL) {
                glowPaint.setShader(new LinearGradient(0f, 0f, w * 0.16f, 0f,
                        Color.argb(72, 170, 170, 255), Color.TRANSPARENT, Shader.TileMode.CLAMP));
                canvas.drawRect(0f, 0f, w * 0.16f, vpH, glowPaint);
                glowPaint.setShader(null);
            }
            if (flashR) {
                glowPaint.setShader(new LinearGradient(w, 0f, w * 0.84f, 0f,
                        Color.argb(72, 170, 170, 255), Color.TRANSPARENT, Shader.TileMode.CLAMP));
                canvas.drawRect(w * 0.84f, 0f, w, vpH, glowPaint);
                glowPaint.setShader(null);
            }

            drawChevron(canvas, margin + dp(6), edgeY, dp(7.5f), -90f,
                    flashL ? Color.argb(240, 255, 255, 255) : Color.argb(54, 170, 170, 255));
            drawChevron(canvas, w - margin - dp(6), edgeY, dp(7.5f), 90f,
                    flashR ? Color.argb(240, 255, 255, 255) : Color.argb(54, 170, 170, 255));
        } else if (flashActive) {
            float cx = w * 0.5f;
            float cy = vpH * 0.5f;
            float deg = 0f;
            if (gestureFlashScan == SnakesNative.SCAN_LEFT)       { cx = margin + dp(18); deg = -90f; }
            else if (gestureFlashScan == SnakesNative.SCAN_RIGHT) { cx = w - margin - dp(18); deg = 90f; }
            else if (gestureFlashScan == SnakesNative.SCAN_UP)    { cy = insetTop + dp(34); deg = 0f; }
            else if (gestureFlashScan == SnakesNative.SCAN_DOWN)  { cy = vpH - dp(26); deg = 180f; }
            drawChevron(canvas, cx, cy, dp(10f), deg, Color.argb(235, 170, 170, 255));
        }
    }

    private void drawChevron(Canvas canvas, float cx, float cy, float sz, float deg, int color) {
        fillPaint.setColor(color);
        canvas.save();
        canvas.translate(cx, cy);
        canvas.rotate(deg);
        arrowPath.reset();
        arrowPath.moveTo(0f, -sz);
        arrowPath.lineTo(sz * 0.90f, sz * 0.64f);
        arrowPath.lineTo(-sz * 0.90f, sz * 0.64f);
        arrowPath.close();
        canvas.drawPath(arrowPath, fillPaint);
        canvas.restore();
    }

    private void drawSteerPad(Canvas canvas, RectF rect, boolean isLeft, boolean pressed, boolean solidDeck) {
        float chamfer = dp(13f);
        buildChamferRectPath(polyPath, rect, chamfer);

        if (pressed) {
            fillPaint.setColor(blendPressFlash(SnakesUi.HEX_FILL, alphaScaled(solidDeck ? 245 : 210, solidDeck)));
            strokePaint.setColor(Color.argb(alphaScaled(255, solidDeck), 255, 255, 255));
        } else {
            fillPaint.setColor(Color.argb(alphaScaled(solidDeck ? 240 : 125, solidDeck), 17, 0, 102));
            strokePaint.setColor(Color.argb(alphaScaled(solidDeck ? 210 : 155, solidDeck), 68, 68, 136));
        }
        strokePaint.setStrokeWidth(dp(pressed ? 1.8f : 1.2f));
        canvas.drawPath(polyPath, fillPaint);
        canvas.drawPath(polyPath, strokePaint);

        // Subtle Snakes horizontal side-rail accent along outer edge
        float railY = rect.centerY();
        float railH = dp(2.0f);
        float railW = dp(10f);
        fillPaint.setColor(pressed
                ? Color.argb(alphaScaled(240, solidDeck), 255, 255, 255)
                : Color.argb(alphaScaled(solidDeck ? 150 : 115, solidDeck), 102, 102, 178));
        if (isLeft) {
            canvas.drawRect(rect.left + dp(2), railY - railH, rect.left + railW, railY + railH, fillPaint);
        } else {
            canvas.drawRect(rect.right - railW, railY - railH, rect.right - dp(2), railY + railH, fillPaint);
        }

        float chevSz = Math.min(dp(14f), Math.min(rect.width(), rect.height()) * 0.16f);
        int chevCol = pressed
                ? SnakesUi.TEXT_WHITE
                : Color.argb(alphaScaled(solidDeck ? 240 : 210, solidDeck), 170, 170, 255);
        drawChevron(canvas, rect.centerX(), rect.centerY() - dp(7f), chevSz, isLeft ? -90f : 90f, chevCol);

        subTextPaint.setColor(pressed
                ? SnakesUi.TEXT_WHITE
                : Color.argb(alphaScaled(solidDeck ? 215 : 185, solidDeck), 170, 170, 255));
        subTextPaint.setTextSize(dp(11.5f));
        Paint.FontMetrics fm = subTextPaint.getFontMetrics();
        float lblY = rect.centerY() + dp(16f) - (fm.ascent + fm.descent) * 0.5f;
        canvas.drawText(isLeft ? "LEFT" : "RIGHT", rect.centerX(), lblY, subTextPaint);
    }

    private void drawWideActionPill(Canvas canvas, ButtonSpec b, boolean pressed, boolean solidDeck) {
        SnakesUi.buildMenuHexPath(polyPath, b.rect.left, b.rect.top, b.rect.right, b.rect.bottom,
                false, getWidth(), density);

        int ar = Color.red(b.accentColor);
        int ag = Color.green(b.accentColor);
        int ab = Color.blue(b.accentColor);
        int fr = Color.red(b.baseFill);
        int fg = Color.green(b.baseFill);
        int fb = Color.blue(b.baseFill);

        if (pressed) {
            fillPaint.setColor(blendPressFlash(b.baseFill, alphaScaled(solidDeck ? 240 : 215, solidDeck)));
            strokePaint.setColor(Color.argb(alphaScaled(255, solidDeck), 255, 255, 255));
        } else {
            fillPaint.setColor(Color.argb(alphaScaled(solidDeck ? 240 : 138, solidDeck), fr, fg, fb));
            strokePaint.setColor(Color.argb(alphaScaled(solidDeck ? 195 : 165, solidDeck), ar, ag, ab));
        }
        strokePaint.setStrokeWidth(dp(pressed ? 1.7f : 1.15f));
        canvas.drawPath(polyPath, fillPaint);
        canvas.drawPath(polyPath, strokePaint);

        int textAlpha = alphaScaled(pressed ? 255 : (solidDeck ? 245 : 220), solidDeck);
        textPaint.setColor(pressed
                ? Color.argb(textAlpha, 255, 255, 255)
                : Color.argb(textAlpha, ar, ag, ab));
        textPaint.setTextSize(dp(12.5f));
        Paint.FontMetrics fm = textPaint.getFontMetrics();
        float mainY = b.rect.centerY() - (fm.ascent + fm.descent) * 0.5f;
        canvas.drawText(b.label, b.rect.centerX(), mainY, textPaint);
    }

    private void drawDpad(Canvas canvas, boolean solidDeck) {
        if (dpadR <= 0f) return;

        // Crisp 8-sided (octagonal) faceted Snakes cyber housing matching the circular touch zone
        buildRegularPolyPath(polyPath, dpadCx, dpadCy, dpadR * 1.03f, 8, 22.5f);
        fillPaint.setColor(Color.argb(alphaScaled(solidDeck ? 245 : 125, solidDeck), 7, 4, 34));
        canvas.drawPath(polyPath, fillPaint);

        strokePaint.setStrokeWidth(dp(1.25f));
        strokePaint.setColor(Color.argb(alphaScaled(solidDeck ? 210 : 155, solidDeck), 68, 68, 136));
        canvas.drawPath(polyPath, strokePaint);

        // Sharp Snakes directional cross in exact #110066 cobalt with chamfered tips
        float armW = dpadR * 0.42f;
        float armLen = dpadR * 0.80f;
        float tipC = dp(5.0f);
        fillPaint.setColor(Color.argb(alphaScaled(solidDeck ? 245 : 155, solidDeck), 17, 0, 102));
        strokePaint.setStrokeWidth(dp(1.0f));
        strokePaint.setColor(Color.argb(alphaScaled(solidDeck ? 165 : 125, solidDeck), 84, 84, 170));

        tmpRect.set(dpadCx - armW * 0.5f, dpadCy - armLen, dpadCx + armW * 0.5f, dpadCy + armLen);
        buildChamferRectPath(polyPath, tmpRect, tipC);
        canvas.drawPath(polyPath, fillPaint);
        canvas.drawPath(polyPath, strokePaint);

        tmpRect.set(dpadCx - armLen, dpadCy - armW * 0.5f, dpadCx + armLen, dpadCy + armW * 0.5f);
        buildChamferRectPath(polyPath, tmpRect, tipC);
        canvas.drawPath(polyPath, fillPaint);
        canvas.drawPath(polyPath, strokePaint);

        // Clean inner center junction fill so cross seams disappear cleanly
        float innerHalf = armW * 0.5f - dp(0.6f);
        canvas.drawRect(dpadCx - innerHalf, dpadCy - innerHalf, dpadCx + innerHalf, dpadCy + innerHalf, fillPaint);

        boolean dimVert = isSmartWideDpadActive();

        // Active directional highlight glow + Snakes geometric chevrons
        drawDpadDirection(canvas, SnakesNative.SCAN_UP,    dpadCx, dpadCy - dpadR * 0.55f, 0f, solidDeck, dimVert);
        drawDpadDirection(canvas, SnakesNative.SCAN_DOWN,  dpadCx, dpadCy + dpadR * 0.55f, 180f, solidDeck, dimVert);
        drawDpadDirection(canvas, SnakesNative.SCAN_LEFT,  dpadCx - dpadR * 0.55f, dpadCy, -90f, solidDeck, false);
        drawDpadDirection(canvas, SnakesNative.SCAN_RIGHT, dpadCx + dpadR * 0.55f, dpadCy, 90f, solidDeck, false);

        // Faceted diamond thumb center well (Snakes geometric motif)
        float wellR = dpadR * 0.165f;
        buildRegularPolyPath(polyPath, dpadCx, dpadCy, wellR, 4, 0f);
        fillPaint.setColor(Color.argb(alphaScaled(solidDeck ? 245 : 155, solidDeck), 7, 4, 34));
        canvas.drawPath(polyPath, fillPaint);
        strokePaint.setStrokeWidth(dp(1.0f));
        strokePaint.setColor(Color.argb(alphaScaled(solidDeck ? 150 : 110, solidDeck), 102, 102, 178));
        canvas.drawPath(polyPath, strokePaint);
    }

    private void drawDpadDirection(Canvas canvas, int scan, float cx, float cy, float deg,
                                   boolean solidDeck, boolean dimmed) {
        boolean active = (activeDpadScan == scan) || isKeyHeld(scan);
        int col;
        if (active) {
            glowPaint.setShader(new RadialGradient(
                    cx, cy, dpadR * 0.34f,
                    new int[] {
                            Color.argb(alphaScaled(200, solidDeck), 170, 170, 255),
                            Color.TRANSPARENT
                    },
                    null, Shader.TileMode.CLAMP));
            canvas.drawCircle(cx, cy, dpadR * 0.34f, glowPaint);
            glowPaint.setShader(null);
            col = SnakesUi.TEXT_WHITE;
        } else if (dimmed) {
            col = Color.argb(alphaScaled(solidDeck ? 72 : 58, solidDeck), 102, 102, 153);
        } else {
            col = Color.argb(alphaScaled(solidDeck ? 235 : 205, solidDeck), 170, 170, 255);
        }
        drawChevron(canvas, cx, cy, dpadR * 0.118f, deg, col);
    }

    private void drawActionButton(Canvas canvas, ButtonSpec b, boolean solidDeck) {
        boolean pressed = isKeyHeld(b.scanCode);
        int ar = Color.red(b.accentColor);
        int ag = Color.green(b.accentColor);
        int ab = Color.blue(b.accentColor);
        int fr = Color.red(b.baseFill);
        int fg = Color.green(b.baseFill);
        int fb = Color.blue(b.baseFill);

        // Horizontal-flat Snakes hexagon (echoing hexagonal arenas & pointed-hex menu bars)
        float hexR = b.radius * 1.04f;
        buildRegularPolyPath(polyPath, b.cx, b.cy, hexR, 6, 0f);

        if (pressed) {
            fillPaint.setColor(blendPressFlash(b.baseFill, alphaScaled(solidDeck ? 245 : 215, solidDeck)));
            strokePaint.setColor(Color.argb(alphaScaled(255, solidDeck), 255, 255, 255));
        } else {
            fillPaint.setColor(Color.argb(alphaScaled(solidDeck ? 242 : 142, solidDeck), fr, fg, fb));
            strokePaint.setColor(Color.argb(alphaScaled(solidDeck ? 205 : 170, solidDeck), ar, ag, ab));
        }
        canvas.drawPath(polyPath, fillPaint);

        strokePaint.setStrokeWidth(dp(pressed ? 1.85f : 1.25f));
        canvas.drawPath(polyPath, strokePaint);

        if (pressed) {
            // Subtle crisp inner facet ring when pressed
            buildRegularPolyPath(polyPath, b.cx, b.cy, hexR * 0.84f, 6, 0f);
            strokePaint.setStrokeWidth(dp(0.85f));
            strokePaint.setColor(Color.argb(alphaScaled(145, solidDeck), 255, 255, 255));
            canvas.drawPath(polyPath, strokePaint);
        }

        int textAlpha = alphaScaled(pressed ? 255 : (solidDeck ? 245 : 220), solidDeck);
        textPaint.setColor(pressed
                ? Color.argb(textAlpha, 255, 255, 255)
                : Color.argb(textAlpha, ar, ag, ab));
        textPaint.setTextSize(b.radius * (b.label.length() > 3 ? 0.34f : 0.44f));

        Paint.FontMetrics fm = textPaint.getFontMetrics();
        if (b.sublabel != null) {
            float mainY = b.cy - b.radius * 0.08f - (fm.ascent + fm.descent) * 0.5f;
            canvas.drawText(b.label, b.cx, mainY, textPaint);

            subTextPaint.setColor(Color.argb(alphaScaled(solidDeck ? 155 : 135, solidDeck), ar, ag, ab));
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
        SnakesUi.buildMenuHexPath(polyPath, b.rect.left, b.rect.top, b.rect.right, b.rect.bottom,
                false, getWidth(), density);

        int ar = Color.red(b.accentColor);
        int ag = Color.green(b.accentColor);
        int ab = Color.blue(b.accentColor);
        int fr = Color.red(b.baseFill);
        int fg = Color.green(b.baseFill);
        int fb = Color.blue(b.baseFill);

        if (pressed) {
            fillPaint.setColor(blendPressFlash(b.baseFill, Math.min(255, (scale * 240) / 255)));
            strokePaint.setColor(Color.argb(scale, 255, 255, 255));
        } else {
            fillPaint.setColor(Color.argb(Math.min(255, (scale * (solidDeck ? 240 : 140)) / 255), fr, fg, fb));
            strokePaint.setColor(Color.argb(Math.min(255, (scale * (solidDeck ? 185 : 155)) / 255),
                    b.id == ControlId.BTN_BRAKE ? ar : 68,
                    b.id == ControlId.BTN_BRAKE ? ag : 68,
                    b.id == ControlId.BTN_BRAKE ? ab : 136));
        }
        strokePaint.setStrokeWidth(dp(pressed ? 1.5f : 1.05f));
        canvas.drawPath(polyPath, fillPaint);
        canvas.drawPath(polyPath, strokePaint);

        int fgCol = pressed
                ? Color.argb(scale, 255, 255, 255)
                : Color.argb(Math.min(255, (scale * 240) / 255), ar, ag, ab);

        if (b.id == ControlId.BTN_SETTINGS) {
            drawGearIcon(canvas, b.rect.centerX(), b.rect.centerY(), dp(6.6f), fgCol);
        } else if (b.id == ControlId.BTN_SOFT_R) {
            float cy = b.rect.centerY();
            boolean compact = b.rect.width() < dp(74);
            textPaint.setColor(fgCol);
            textPaint.setTextSize(dp(compact ? 10.0f : 11.2f));
            Paint.FontMetrics fm = textPaint.getFontMetrics();
            float textY = cy - (fm.ascent + fm.descent) * 0.5f;
            float iconX = b.rect.centerX() - dp(compact ? 17.5f : 21f);
            fillPaint.setColor(fgCol);
            float barH = dp(8.0f);
            float barW = dp(2.0f);
            canvas.drawRect(iconX - dp(2.6f), cy - barH * 0.5f, iconX - dp(2.6f) + barW, cy + barH * 0.5f, fillPaint);
            canvas.drawRect(iconX + dp(1.0f), cy - barH * 0.5f, iconX + dp(1.0f) + barW, cy + barH * 0.5f, fillPaint);
            canvas.drawText(b.label, b.rect.centerX() + dp(5f), textY, textPaint);
        } else {
            textPaint.setColor(fgCol);
            textPaint.setTextSize(dp(b.rect.width() < dp(62) ? 10.2f : 11.2f));
            Paint.FontMetrics fm = textPaint.getFontMetrics();
            float textY = b.rect.centerY() - (fm.ascent + fm.descent) * 0.5f;
            canvas.drawText(b.label, b.rect.centerX(), textY, textPaint);
        }
    }

    private void drawGearIcon(Canvas canvas, float cx, float cy, float r, int color) {
        iconPaint.setColor(color);
        iconPaint.setStrokeWidth(dp(1.9f));
        canvas.drawCircle(cx, cy, r * 0.54f, iconPaint);
        float innerR = r * 0.62f;
        float outerR = r * 0.96f;
        iconPaint.setStrokeWidth(dp(2.2f));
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
