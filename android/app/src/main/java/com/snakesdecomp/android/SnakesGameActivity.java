package com.snakesdecomp.android;

import android.app.Dialog;
import android.content.Intent;
import android.content.res.Configuration;
import android.graphics.Color;
import android.graphics.Typeface;
import android.graphics.drawable.ColorDrawable;
import android.hardware.input.InputManager;
import android.media.AudioAttributes;
import android.media.AudioFocusRequest;
import android.media.AudioManager;
import android.os.Build;
import android.os.Bundle;
import android.os.VibrationEffect;
import android.os.Vibrator;
import android.os.VibratorManager;
import android.view.Choreographer;
import android.view.Gravity;
import android.view.InputDevice;
import android.view.KeyEvent;
import android.view.View;
import android.view.ViewGroup;
import android.view.Window;
import android.view.WindowInsets;
import android.view.WindowInsetsController;
import android.view.WindowManager;
import android.widget.LinearLayout;
import android.widget.RelativeLayout;
import android.widget.ScrollView;
import android.widget.TextView;

import org.libsdl.app.SDLActivity;

/**
 * Native SDL3 gameplay activity running in an isolated ":game" process so returning to setup
 * or relaunching always starts with clean C runtime state.
 * Supports seamless Portrait <-> Landscape rotation, Snakes-styled multi-touch overlay,
 * Bluetooth/USB gamepads, gameplay haptics, Android Audio Focus, and an auto-pausing in-game options overlay.
 */
public final class SnakesGameActivity extends SDLActivity
        implements TouchOverlayView.Listener, InputManager.InputDeviceListener {

    private GamePrefs prefs;
    private TouchOverlayView touchOverlay;
    private InputManager inputManager;
    private AudioManager audioManager;
    private AudioFocusRequest audioFocusRequest;
    private Vibrator vibrator;
    private Dialog settingsDialog;
    private boolean hasPhysicalGamepad = false;
    private boolean hapticPollActive = false;
    private boolean hasAudioFocus = false;
    private boolean activityResumed = false;

    private final AudioManager.OnAudioFocusChangeListener audioFocusListener = focusChange -> {
        switch (focusChange) {
            case AudioManager.AUDIOFOCUS_GAIN:
                hasAudioFocus = true;
                pushAudioFocus(false, 1.0f);
                break;
            case AudioManager.AUDIOFOCUS_LOSS_TRANSIENT_CAN_DUCK:
                pushAudioFocus(false, 0.25f);
                break;
            case AudioManager.AUDIOFOCUS_LOSS_TRANSIENT:
                pushAudioFocus(true, 0.0f);
                break;
            case AudioManager.AUDIOFOCUS_LOSS:
                hasAudioFocus = false;
                pushAudioFocus(true, 0.0f);
                break;
            default:
                break;
        }
    };

    private final Choreographer.FrameCallback hapticFrameCallback = new Choreographer.FrameCallback() {
        @Override
        public void doFrame(long frameTimeNanos) {
            if (!hapticPollActive) return;
            if (!mBrokenLibraries && prefs != null && prefs.haptics) {
                try {
                    int ev = SnakesNative.nativePollHapticEvent();
                    if (ev != SnakesNative.HAPTIC_NONE) {
                        triggerGameplayHaptic(ev);
                    }
                } catch (UnsatisfiedLinkError ignored) {
                }
            }
            Choreographer.getInstance().postFrameCallback(this);
        }
    };

    @Override
    protected String[] getLibraries() {
        return new String[] { "SDL3", "main" };
    }

    @Override
    protected String[] getArguments() {
        if (prefs == null) {
            prefs = GamePrefs.load(this);
        }
        String appDir = GameDataManager.getAppDir(this).getAbsolutePath();
        String saveDir = GameDataManager.getSaveDir(this).getAbsolutePath();
        return prefs.buildNativeArgs(appDir, saveDir);
    }

    @Override
    protected void onCreate(Bundle savedInstanceState) {
        prefs = GamePrefs.load(this);

        getWindow().addFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON);
        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.P) {
            WindowManager.LayoutParams lp = getWindow().getAttributes();
            lp.layoutInDisplayCutoutMode = WindowManager.LayoutParams.LAYOUT_IN_DISPLAY_CUTOUT_MODE_SHORT_EDGES;
            getWindow().setAttributes(lp);
        }
        setVolumeControlStream(AudioManager.STREAM_MUSIC);

        super.onCreate(savedInstanceState);

        applyImmersiveMode();
        initVibrator();
        audioManager = (AudioManager) getSystemService(AUDIO_SERVICE);

        touchOverlay = new TouchOverlayView(this, this);
        RelativeLayout.LayoutParams params = new RelativeLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT,
                ViewGroup.LayoutParams.MATCH_PARENT);
        if (mLayout != null) {
            mLayout.addView(touchOverlay, params);
            mLayout.setOnApplyWindowInsetsListener((v, insets) -> {
                updateSafeInsets(insets);
                return insets;
            });
            mLayout.requestApplyInsets();
        }

        inputManager = (InputManager) getSystemService(INPUT_SERVICE);
        if (inputManager != null) {
            inputManager.registerInputDeviceListener(this, null);
        }
        refreshGamepadPresence();
        syncTouchOverlay();
    }

    private void pushAudioFocus(boolean paused, float duckGain) {
        if (mBrokenLibraries) return;
        try {
            SnakesNative.nativeSetAudioFocus(paused, duckGain);
        } catch (UnsatisfiedLinkError ignored) {
        }
    }

    private void syncAudioFocus() {
        if (audioManager == null) return;
        if (!activityResumed || prefs == null || prefs.audioVolume <= 0) {
            abandonAudioFocus();
            pushAudioFocus(false, 1.0f);
            return;
        }
        if (hasAudioFocus) {
            pushAudioFocus(false, 1.0f);
            return;
        }
        int res;
        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.O) {
            if (audioFocusRequest == null) {
                AudioAttributes attrs = new AudioAttributes.Builder()
                        .setUsage(AudioAttributes.USAGE_GAME)
                        .setContentType(AudioAttributes.CONTENT_TYPE_SONIFICATION)
                        .build();
                audioFocusRequest = new AudioFocusRequest.Builder(AudioManager.AUDIOFOCUS_GAIN)
                        .setAudioAttributes(attrs)
                        .setAcceptsDelayedFocusGain(true)
                        .setWillPauseWhenDucked(false)
                        .setOnAudioFocusChangeListener(audioFocusListener)
                        .build();
            }
            res = audioManager.requestAudioFocus(audioFocusRequest);
        } else {
            @SuppressWarnings("deprecation")
            int legacyRes = audioManager.requestAudioFocus(
                    audioFocusListener, AudioManager.STREAM_MUSIC, AudioManager.AUDIOFOCUS_GAIN);
            res = legacyRes;
        }
        if (res == AudioManager.AUDIOFOCUS_REQUEST_GRANTED) {
            hasAudioFocus = true;
            pushAudioFocus(false, 1.0f);
        } else {
            hasAudioFocus = false;
            pushAudioFocus(true, 0.0f);
        }
    }

    private void abandonAudioFocus() {
        if (audioManager == null) return;
        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.O) {
            if (audioFocusRequest != null) {
                audioManager.abandonAudioFocusRequest(audioFocusRequest);
            }
        } else {
            @SuppressWarnings("deprecation")
            int ignored = audioManager.abandonAudioFocus(audioFocusListener);
        }
        hasAudioFocus = false;
    }

    private void initVibrator() {
        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.S) {
            VibratorManager vm = (VibratorManager) getSystemService(VIBRATOR_MANAGER_SERVICE);
            if (vm != null) vibrator = vm.getDefaultVibrator();
        } else {
            @SuppressWarnings("deprecation")
            Vibrator v = (Vibrator) getSystemService(VIBRATOR_SERVICE);
            vibrator = v;
        }
    }

    private void triggerGameplayHaptic(int event) {
        if (vibrator == null || !vibrator.hasVibrator()) return;
        long ms;
        int amp;
        switch (event) {
            case SnakesNative.HAPTIC_PICKUP:
                ms = 14L; amp = 82;
                break;
            case SnakesNative.HAPTIC_BOOST:
                ms = 16L; amp = 98;
                break;
            case SnakesNative.HAPTIC_COMBO:
                ms = 28L; amp = 158;
                break;
            case SnakesNative.HAPTIC_WALL:
                ms = 40L; amp = 212;
                break;
            case SnakesNative.HAPTIC_DEATH:
                ms = 85L; amp = 255;
                break;
            default:
                return;
        }
        try {
            if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.O) {
                vibrator.vibrate(VibrationEffect.createOneShot(ms, amp));
            } else {
                @SuppressWarnings("deprecation")
                long dur = ms;
                vibrator.vibrate(dur);
            }
        } catch (SecurityException ignored) {
        }
    }

    private void startHapticPolling() {
        if (hapticPollActive) return;
        hapticPollActive = true;
        Choreographer.getInstance().postFrameCallback(hapticFrameCallback);
    }

    private void stopHapticPolling() {
        if (!hapticPollActive) return;
        hapticPollActive = false;
        Choreographer.getInstance().removeFrameCallback(hapticFrameCallback);
    }

    private void updateSafeInsets(WindowInsets insets) {
        if (touchOverlay == null || insets == null) return;
        int left = 0, top = 0, right = 0, bottom = 0;
        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.R) {
            android.graphics.Insets cut = insets.getInsets(
                    WindowInsets.Type.displayCutout() | WindowInsets.Type.systemGestures());
            android.graphics.Insets dc = insets.getInsets(WindowInsets.Type.displayCutout());
            left = dc.left;
            top = dc.top;
            right = dc.right;
            bottom = Math.max(dc.bottom, cut.bottom / 2);
        } else if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.P && insets.getDisplayCutout() != null) {
            android.view.DisplayCutout dc = insets.getDisplayCutout();
            left = dc.getSafeInsetLeft();
            top = dc.getSafeInsetTop();
            right = dc.getSafeInsetRight();
            bottom = dc.getSafeInsetBottom();
        }
        touchOverlay.setSafeInsets(left, top, right, bottom);
    }

    private void applyImmersiveMode() {
        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.R) {
            getWindow().setDecorFitsSystemWindows(false);
            WindowInsetsController ctrl = getWindow().getInsetsController();
            if (ctrl != null) {
                ctrl.hide(WindowInsets.Type.statusBars() | WindowInsets.Type.navigationBars());
                ctrl.setSystemBarsBehavior(
                        WindowInsetsController.BEHAVIOR_SHOW_TRANSIENT_BARS_BY_SWIPE);
            }
        } else {
            @SuppressWarnings("deprecation")
            int flags = View.SYSTEM_UI_FLAG_IMMERSIVE_STICKY
                    | View.SYSTEM_UI_FLAG_LAYOUT_STABLE
                    | View.SYSTEM_UI_FLAG_LAYOUT_HIDE_NAVIGATION
                    | View.SYSTEM_UI_FLAG_LAYOUT_FULLSCREEN
                    | View.SYSTEM_UI_FLAG_HIDE_NAVIGATION
                    | View.SYSTEM_UI_FLAG_FULLSCREEN;
            getWindow().getDecorView().setSystemUiVisibility(flags);
        }
    }

    @Override
    public void onWindowFocusChanged(boolean hasFocus) {
        super.onWindowFocusChanged(hasFocus);
        if (hasFocus) {
            applyImmersiveMode();
        } else if (touchOverlay != null) {
            touchOverlay.releaseAllTrackedKeys();
        }
    }

    @Override
    public void onConfigurationChanged(Configuration newConfig) {
        super.onConfigurationChanged(newConfig);
        applyImmersiveMode();
        if (mLayout != null) {
            mLayout.requestApplyInsets();
        }
    }

    @Override
    protected void onResume() {
        super.onResume();
        activityResumed = true;
        applyImmersiveMode();
        if (mLayout != null) {
            mLayout.requestApplyInsets();
        }
        if (touchOverlay != null) {
            touchOverlay.forceResyncLayout();
        }
        syncAudioFocus();
        startHapticPolling();
    }

    @Override
    protected void onPause() {
        activityResumed = false;
        abandonAudioFocus();
        stopHapticPolling();
        if (touchOverlay != null) {
            touchOverlay.releaseAllTrackedKeys();
        }
        super.onPause();
    }

    @Override
    protected void onDestroy() {
        activityResumed = false;
        abandonAudioFocus();
        stopHapticPolling();
        if (!mBrokenLibraries) {
            try {
                SnakesNative.nativeSetSettingsPaused(false);
            } catch (UnsatisfiedLinkError ignored) {
            }
        }
        if (settingsDialog != null && settingsDialog.isShowing()) {
            settingsDialog.dismiss();
        }
        if (inputManager != null) {
            inputManager.unregisterInputDeviceListener(this);
        }
        super.onDestroy();
        android.os.Process.killProcess(android.os.Process.myPid());
    }

    @Override
    public boolean dispatchKeyEvent(KeyEvent event) {
        if (event.getKeyCode() == KeyEvent.KEYCODE_BACK) {
            if (settingsDialog != null && settingsDialog.isShowing()) {
                return super.dispatchKeyEvent(event);
            }
            if (event.getAction() == KeyEvent.ACTION_DOWN && event.getRepeatCount() == 0) {
                SnakesNative.nativeSendKey(SnakesNative.SCAN_SOFT_R, SnakesNative.KEY_SOFT_R, true);
            } else if (event.getAction() == KeyEvent.ACTION_UP) {
                SnakesNative.nativeSendKey(SnakesNative.SCAN_SOFT_R, SnakesNative.KEY_SOFT_R, false);
            }
            return true;
        }
        return super.dispatchKeyEvent(event);
    }

    private void refreshGamepadPresence() {
        boolean found = false;
        if (inputManager != null) {
            int[] ids = inputManager.getInputDeviceIds();
            for (int id : ids) {
                InputDevice dev = inputManager.getInputDevice(id);
                if (dev == null) continue;
                int src = dev.getSources();
                if (((src & InputDevice.SOURCE_GAMEPAD) == InputDevice.SOURCE_GAMEPAD)
                        || ((src & InputDevice.SOURCE_JOYSTICK) == InputDevice.SOURCE_JOYSTICK)) {
                    found = true;
                    break;
                }
            }
        }
        hasPhysicalGamepad = found;
    }

    private void syncTouchOverlay() {
        if (touchOverlay == null || prefs == null) return;
        boolean show;
        if (GamePrefs.TOUCH_ALWAYS.equals(prefs.touchMode)) {
            show = true;
        } else if (GamePrefs.TOUCH_HIDDEN.equals(prefs.touchMode)) {
            show = false;
        } else {
            show = !hasPhysicalGamepad;
        }
        touchOverlay.applyPrefs(show, prefs.touchOpacity, prefs.haptics,
                prefs.touchLayout, prefs.smartDpad, prefs.extraButtons, prefs.ctrlSteerMode,
                prefs.touchMirror, prefs.touchScale);
    }

    @Override
    public void onInputDeviceAdded(int deviceId) {
        refreshGamepadPresence();
        syncTouchOverlay();
    }

    @Override
    public void onInputDeviceRemoved(int deviceId) {
        refreshGamepadPresence();
        syncTouchOverlay();
    }

    @Override
    public void onInputDeviceChanged(int deviceId) {
        refreshGamepadPresence();
        syncTouchOverlay();
    }

    @Override
    public void onViewportChanged(int x, int y, int w, int h) {
        if (!mBrokenLibraries) {
            SnakesNative.nativeSetViewportRect(x, y, w, h);
        }
    }

    @Override
    public void onOpenSettings() {
        if (touchOverlay != null) {
            touchOverlay.releaseAllTrackedKeys();
        }
        showInGameSettingsDialog();
    }

    private int dp(float v) {
        return SnakesUi.dp(this, v);
    }

    private SnakesUi.HexBarButton makeSegBtn(String label, float heightDp) {
        SnakesUi.HexBarButton btn = new SnakesUi.HexBarButton(
                this, label, SnakesUi.HexBarButton.Style.SECONDARY);
        btn.setShowRails(false);
        btn.setBarHeightDp(heightDp);
        return btn;
    }

    private LinearLayout makeSegRow(SnakesUi.HexBarButton... buttons) {
        LinearLayout row = new LinearLayout(this);
        row.setOrientation(LinearLayout.HORIZONTAL);
        for (int i = 0; i < buttons.length; i++) {
            LinearLayout.LayoutParams lp = new LinearLayout.LayoutParams(
                    0, ViewGroup.LayoutParams.WRAP_CONTENT, 1f);
            if (i < buttons.length - 1) {
                lp.setMarginEnd(dp(6));
            }
            row.addView(buttons[i], lp);
        }
        return row;
    }

    private TextView makeHintText() {
        TextView tv = new TextView(this);
        tv.setTextColor(SnakesUi.TEXT_MUTED);
        tv.setTextSize(11.5f);
        tv.setPadding(dp(4), dp(4), dp(4), dp(2));
        return tv;
    }

    private void showInGameSettingsDialog() {
        if (settingsDialog != null && settingsDialog.isShowing()) return;

        Dialog dlg = new Dialog(this);
        dlg.requestWindowFeature(Window.FEATURE_NO_TITLE);
        if (dlg.getWindow() != null) {
            dlg.getWindow().setBackgroundDrawable(new ColorDrawable(Color.TRANSPARENT));
        }

        LinearLayout frame = new LinearLayout(this);
        frame.setOrientation(LinearLayout.VERTICAL);
        frame.setBackground(new SnakesUi.ChamferedPanelDrawable(
                this, Color.argb(246, 6, 7, 22), SnakesUi.PANEL_BORDER, 10f));
        frame.setPadding(dp(16), dp(14), dp(16), dp(14));

        TextView header = new TextView(this);
        header.setText("Options");
        header.setGravity(Gravity.CENTER);
        header.setTextColor(SnakesUi.TEXT_WHITE);
        header.setTextSize(17.5f);
        header.setTypeface(SnakesUi.boldTypeface());
        header.setPadding(0, 0, 0, dp(8));
        frame.addView(header);

        // 2-Tab Selector: Controls Lab (default) | Display & Audio
        SnakesUi.HexBarButton tabControls = makeSegBtn("Controls Lab", 35f);
        SnakesUi.HexBarButton tabDisplay  = makeSegBtn("Display & Audio", 35f);
        LinearLayout tabBar = makeSegRow(tabControls, tabDisplay);
        LinearLayout.LayoutParams tabLp = new LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT);
        tabLp.bottomMargin = dp(8);
        frame.addView(tabBar, tabLp);

        frame.addView(SnakesUi.makeDivider(this));

        ScrollView scroll = new ScrollView(this);
        scroll.setVerticalScrollBarEnabled(false);
        LinearLayout.LayoutParams scrollLp = new LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, 0, 1f);
        scrollLp.topMargin = dp(4);
        frame.addView(scroll, scrollLp);

        LinearLayout tabHost = new LinearLayout(this);
        tabHost.setOrientation(LinearLayout.VERTICAL);
        scroll.addView(tabHost);

        // ==================== TAB 1: CONTROLS LAB ====================
        LinearLayout controlsTab = new LinearLayout(this);
        controlsTab.setOrientation(LinearLayout.VERTICAL);
        tabHost.addView(controlsTab);

        // Preset header + active badge
        LinearLayout presetHdrRow = new LinearLayout(this);
        presetHdrRow.setOrientation(LinearLayout.HORIZONTAL);
        presetHdrRow.setGravity(Gravity.CENTER_VERTICAL);
        presetHdrRow.setPadding(dp(4), dp(8), dp(4), dp(6));

        TextView presetTitle = new TextView(this);
        presetTitle.setText("PRESET");
        presetTitle.setTextColor(SnakesUi.TEXT_PERIWINKLE);
        presetTitle.setTextSize(12f);
        presetTitle.setTypeface(SnakesUi.boldTypeface());
        presetTitle.setLetterSpacing(0.08f);
        presetHdrRow.addView(presetTitle, new LinearLayout.LayoutParams(
                0, ViewGroup.LayoutParams.WRAP_CONTENT, 1f));

        TextView presetBadge = new TextView(this);
        presetBadge.setTextSize(11.5f);
        presetBadge.setTypeface(SnakesUi.mediumTypeface());
        presetHdrRow.addView(presetBadge);
        controlsTab.addView(presetHdrRow);

        SnakesUi.HexBarButton btnPreOrig   = makeSegBtn("Original", 35f);
        SnakesUi.HexBarButton btnPreCrisp  = makeSegBtn("Crisp", 35f);
        SnakesUi.HexBarButton btnPreArcade = makeSegBtn("Arcade", 35f);
        controlsTab.addView(makeSegRow(btnPreOrig, btnPreCrisp, btnPreArcade));

        TextView presetHint = makeHintText();
        controlsTab.addView(presetHint);

        // Steering Mode
        controlsTab.addView(SnakesUi.makeSectionLabel(this, "STEERING MODE", 12, 6));
        SnakesUi.HexBarButton btnSteerRel   = makeSegBtn("Relative", 35f);
        SnakesUi.HexBarButton btnSteerFixed = makeSegBtn("4-Way Fix", 35f);
        SnakesUi.HexBarButton btnSteerChase = makeSegBtn("4-Way Cam", 35f);
        controlsTab.addView(makeSegRow(btnSteerRel, btnSteerFixed, btnSteerChase));

        TextView steerHint = makeHintText();
        controlsTab.addView(steerHint);

        // Responsiveness Section
        controlsTab.addView(SnakesUi.makeSectionLabel(this, "RESPONSIVENESS", 12, 2));

        final Runnable[] syncControlsRef = new Runnable[1];

        SnakesUi.ToggleRow swTapLatch = new SnakesUi.ToggleRow(this, "Fix Dropped Taps",
                "Latch quick taps between 21 Hz ticks", prefs.ctrlTapLatch, v -> {
            prefs.ctrlTapLatch = v;
            applyLivePrefs();
            if (syncControlsRef[0] != null) syncControlsRef[0].run();
        });
        controlsTab.addView(swTapLatch);
        controlsTab.addView(SnakesUi.makeDivider(this));

        SnakesUi.ToggleRow swTurnQueue = new SnakesUi.ToggleRow(this, "2-Step Turn Queue",
                "Buffer rapid L→L hairpins & L→R weaves", prefs.ctrlTurnQueue, v -> {
            prefs.ctrlTurnQueue = v;
            applyLivePrefs();
            if (syncControlsRef[0] != null) syncControlsRef[0].run();
        });
        controlsTab.addView(swTurnQueue);
        controlsTab.addView(SnakesUi.makeDivider(this));

        SnakesUi.ToggleRow swLowLatency = new SnakesUi.ToggleRow(this, "Low-Latency Pacing",
                "Visual-synced center turns & zero-lag 60/120 Hz camera", prefs.ctrlLowLatency, v -> {
            prefs.ctrlLowLatency = v;
            applyLivePrefs();
            if (syncControlsRef[0] != null) syncControlsRef[0].run();
        });
        controlsTab.addView(swLowLatency);
        controlsTab.addView(SnakesUi.makeDivider(this));

        // Corner Grace
        TextView graceLabel = new TextView(this);
        graceLabel.setText("Late-Turn Corner Grace");
        graceLabel.setTextColor(SnakesUi.TEXT_WHITE);
        graceLabel.setTextSize(14f);
        graceLabel.setTypeface(SnakesUi.mediumTypeface());
        graceLabel.setPadding(dp(4), dp(10), dp(4), dp(6));
        controlsTab.addView(graceLabel);

        SnakesUi.HexBarButton btnGrace0 = makeSegBtn("Off", 34f);
        SnakesUi.HexBarButton btnGrace1 = makeSegBtn("1 Step", 34f);
        SnakesUi.HexBarButton btnGrace2 = makeSegBtn("2 Steps", 34f);
        controlsTab.addView(makeSegRow(btnGrace0, btnGrace1, btnGrace2));

        TextView graceHint = makeHintText();
        graceHint.setText("Off turns strictly on the lit tile; 1–2 rewinds late taps to the previous tile");
        controlsTab.addView(graceHint);

        // Feel Tuning Sliders
        controlsTab.addView(SnakesUi.makeSectionLabel(this, "FEEL TUNING", 12, 2));

        TextView snapLabel = new TextView(this);
        snapLabel.setTextColor(SnakesUi.TEXT_WHITE);
        snapLabel.setTextSize(13.5f);
        snapLabel.setTypeface(SnakesUi.mediumTypeface());
        snapLabel.setPadding(dp(4), dp(6), dp(4), dp(0));
        controlsTab.addView(snapLabel);

        TextView snapSub = makeHintText();
        snapSub.setText("0% original wide spline → 100% crisp corner snap");
        snapSub.setPadding(dp(4), dp(1), dp(4), dp(2));
        controlsTab.addView(snapSub);

        SnakesUi.EvolverSlider snapSlider = new SnakesUi.EvolverSlider(
                this, 0, 100, prefs.ctrlTurnSnap, (val, finalCommit) -> {
            prefs.ctrlTurnSnap = val;
            snapLabel.setText("Turn Snap: " + val + "%");
            prefs.pushToNative();
            if (finalCommit) {
                prefs.save(SnakesGameActivity.this);
            }
            if (syncControlsRef[0] != null) syncControlsRef[0].run();
        });
        controlsTab.addView(snapSlider);

        TextView camLabel = new TextView(this);
        camLabel.setTextColor(SnakesUi.TEXT_WHITE);
        camLabel.setTextSize(13.5f);
        camLabel.setTypeface(SnakesUi.mediumTypeface());
        camLabel.setPadding(dp(4), dp(8), dp(4), dp(0));
        controlsTab.addView(camLabel);

        TextView camSub = makeHintText();
        camSub.setText("35% original floaty swing → 100% tight lock");
        camSub.setPadding(dp(4), dp(1), dp(4), dp(2));
        controlsTab.addView(camSub);

        SnakesUi.EvolverSlider camSlider = new SnakesUi.EvolverSlider(
                this, 35, 100, prefs.ctrlCamStiffness, (val, finalCommit) -> {
            prefs.ctrlCamStiffness = val;
            camLabel.setText("Camera Stiffness: " + val + "%");
            prefs.pushToNative();
            if (finalCommit) {
                prefs.save(SnakesGameActivity.this);
            }
            if (syncControlsRef[0] != null) syncControlsRef[0].run();
        });
        controlsTab.addView(camSlider);

        // Touchscreen Controls Section
        controlsTab.addView(SnakesUi.makeSectionLabel(this, "TOUCHSCREEN", 14, 6));

        SnakesUi.HexBarButton btnLayDpad  = makeSegBtn("D-Pad", 35f);
        SnakesUi.HexBarButton btnLaySplit = makeSegBtn("L/R Pads", 35f);
        SnakesUi.HexBarButton btnLaySwipe = makeSegBtn("Swipe/Tap", 35f);
        controlsTab.addView(makeSegRow(btnLayDpad, btnLaySplit, btnLaySwipe));

        TextView layoutHint = makeHintText();
        controlsTab.addView(layoutHint);

        SnakesUi.ToggleRow swSmartDpad = new SnakesUi.ToggleRow(this, "Smart Gameplay D-Pad",
                "Wider ±68° Left/Right zones & tighter deadzone", prefs.smartDpad, v -> {
            prefs.smartDpad = v;
            applyLivePrefs();
            if (syncControlsRef[0] != null) syncControlsRef[0].run();
        });
        controlsTab.addView(swSmartDpad);
        controlsTab.addView(SnakesUi.makeDivider(this));

        SnakesUi.ToggleRow swExtraBtns = new SnakesUi.ToggleRow(this, "Extra Action Buttons",
                "Camera ('3'), Brake ('8') & Hex Sharp ('2')", prefs.extraButtons, v -> {
            prefs.extraButtons = v;
            applyLivePrefs();
        });
        controlsTab.addView(swExtraBtns);
        controlsTab.addView(SnakesUi.makeDivider(this));

        SnakesUi.ToggleRow swMirror = new SnakesUi.ToggleRow(this, "Left-Handed / Mirrored Deck",
                "Swap D-pad and action buttons horizontally", prefs.touchMirror, v -> {
            prefs.touchMirror = v;
            applyLivePrefs();
        });
        controlsTab.addView(swMirror);
        controlsTab.addView(SnakesUi.makeDivider(this));

        SnakesUi.ToggleRow swHaptics = new SnakesUi.ToggleRow(this, "Haptics & Vibration",
                "Vibration on controls, pickups, boosts & hits", prefs.haptics, v -> {
            prefs.haptics = v;
            applyLivePrefs();
        });
        controlsTab.addView(swHaptics);
        controlsTab.addView(SnakesUi.makeDivider(this));

        // On-Screen Visibility Mode
        TextView visHdr = new TextView(this);
        visHdr.setText("On-Screen Controls");
        visHdr.setTextColor(SnakesUi.TEXT_PERIWINKLE);
        visHdr.setTextSize(12.5f);
        visHdr.setTypeface(SnakesUi.mediumTypeface());
        visHdr.setPadding(dp(4), dp(10), 0, dp(6));
        controlsTab.addView(visHdr);

        SnakesUi.HexBarButton btnAuto   = makeSegBtn("Auto", 34f);
        SnakesUi.HexBarButton btnAlways = makeSegBtn("Always", 34f);
        SnakesUi.HexBarButton btnHide   = makeSegBtn("Hide", 34f);
        controlsTab.addView(makeSegRow(btnAuto, btnAlways, btnHide));

        // Control Size Scale Slider
        TextView scaleLabel = new TextView(this);
        scaleLabel.setText("Control Size: " + prefs.touchScale + "%");
        scaleLabel.setTextColor(SnakesUi.TEXT_PERIWINKLE);
        scaleLabel.setTextSize(12.5f);
        scaleLabel.setTypeface(SnakesUi.mediumTypeface());
        scaleLabel.setPadding(dp(4), dp(12), 0, dp(2));
        controlsTab.addView(scaleLabel);

        SnakesUi.EvolverSlider scaleSlider = new SnakesUi.EvolverSlider(
                this, 80, 125, prefs.touchScale, (val, finalCommit) -> {
            prefs.touchScale = val;
            scaleLabel.setText("Control Size: " + val + "%");
            syncTouchOverlay();
            if (finalCommit) {
                prefs.save(SnakesGameActivity.this);
            }
        });
        controlsTab.addView(scaleSlider);

        // Landscape Opacity Slider
        TextView opLabel = new TextView(this);
        opLabel.setText("Landscape Opacity: " + prefs.touchOpacity + "%");
        opLabel.setTextColor(SnakesUi.TEXT_PERIWINKLE);
        opLabel.setTextSize(12.5f);
        opLabel.setTypeface(SnakesUi.mediumTypeface());
        opLabel.setPadding(dp(4), dp(10), 0, dp(2));
        controlsTab.addView(opLabel);

        SnakesUi.EvolverSlider opSlider = new SnakesUi.EvolverSlider(
                this, 30, 100, prefs.touchOpacity, (val, finalCommit) -> {
            prefs.touchOpacity = val;
            opLabel.setText("Landscape Opacity: " + val + "%");
            syncTouchOverlay();
            if (finalCommit) {
                prefs.save(SnakesGameActivity.this);
            }
        });
        controlsTab.addView(opSlider);

        // Sync helper keeping all Controls Lab widgets & badges in lockstep
        Runnable syncControlsUi = () -> {
            String pre = prefs.currentPresetName();
            btnPreOrig.setStyle("original".equals(pre)
                    ? SnakesUi.HexBarButton.Style.PRIMARY : SnakesUi.HexBarButton.Style.SECONDARY);
            btnPreCrisp.setStyle("crisp".equals(pre)
                    ? SnakesUi.HexBarButton.Style.PRIMARY : SnakesUi.HexBarButton.Style.SECONDARY);
            btnPreArcade.setStyle("arcade".equals(pre)
                    ? SnakesUi.HexBarButton.Style.PRIMARY : SnakesUi.HexBarButton.Style.SECONDARY);

            if ("original".equals(pre)) {
                presetBadge.setText("Original");
                presetBadge.setTextColor(SnakesUi.TEXT_PERIWINKLE);
                presetHint.setText("Bit-exact N-Gage / S60 input, spline & camera");
            } else if ("crisp".equals(pre)) {
                presetBadge.setText("Crisp");
                presetBadge.setTextColor(SnakesUi.ACCENT_GREEN);
                presetHint.setText("Snappy relative steering with tap-latch & turn queue");
            } else if ("arcade".equals(pre)) {
                presetBadge.setText("Arcade");
                presetBadge.setTextColor(SnakesUi.ACCENT_CYAN);
                presetHint.setText("Fixed North-Up 4-way steering, instant turns & tight camera");
            } else {
                presetBadge.setText("Custom");
                presetBadge.setTextColor(SnakesUi.EVOLVER_HI);
                presetHint.setText("Custom experiment — tap any preset to reset");
            }

            btnSteerRel.setStyle(prefs.ctrlSteerMode == GamePrefs.STEER_RELATIVE
                    ? SnakesUi.HexBarButton.Style.PRIMARY : SnakesUi.HexBarButton.Style.SECONDARY);
            btnSteerFixed.setStyle(prefs.ctrlSteerMode == GamePrefs.STEER_4WAY_FIXED
                    ? SnakesUi.HexBarButton.Style.PRIMARY : SnakesUi.HexBarButton.Style.SECONDARY);
            btnSteerChase.setStyle(prefs.ctrlSteerMode == GamePrefs.STEER_4WAY_CHASE
                    ? SnakesUi.HexBarButton.Style.PRIMARY : SnakesUi.HexBarButton.Style.SECONDARY);

            if (prefs.ctrlSteerMode == GamePrefs.STEER_4WAY_FIXED) {
                steerHint.setText("Fixed North-Up camera — press screen Up/Down/Left/Right");
            } else if (prefs.ctrlSteerMode == GamePrefs.STEER_4WAY_CHASE) {
                steerHint.setText("Chase cam — Left/Right turn, Up cancels, Down smart U-turns");
            } else {
                steerHint.setText("Classic relative steering — Left/Right turn from snake head");
            }

            swTapLatch.setChecked(prefs.ctrlTapLatch);
            swTurnQueue.setChecked(prefs.ctrlTurnQueue);
            swLowLatency.setChecked(prefs.ctrlLowLatency);
            swSmartDpad.setChecked(prefs.smartDpad);

            btnGrace0.setStyle(prefs.ctrlCornerGrace == 0
                    ? SnakesUi.HexBarButton.Style.PRIMARY : SnakesUi.HexBarButton.Style.SECONDARY);
            btnGrace1.setStyle(prefs.ctrlCornerGrace == 1
                    ? SnakesUi.HexBarButton.Style.PRIMARY : SnakesUi.HexBarButton.Style.SECONDARY);
            btnGrace2.setStyle(prefs.ctrlCornerGrace == 2
                    ? SnakesUi.HexBarButton.Style.PRIMARY : SnakesUi.HexBarButton.Style.SECONDARY);

            snapLabel.setText("Turn Snap: " + prefs.ctrlTurnSnap + "%");
            snapSlider.setValue(prefs.ctrlTurnSnap);
            camLabel.setText("Camera Stiffness: " + prefs.ctrlCamStiffness + "%");
            camSlider.setValue(prefs.ctrlCamStiffness);

            btnLayDpad.setStyle(GamePrefs.LAYOUT_DPAD.equals(prefs.touchLayout)
                    ? SnakesUi.HexBarButton.Style.PRIMARY : SnakesUi.HexBarButton.Style.SECONDARY);
            btnLaySplit.setStyle(GamePrefs.LAYOUT_SPLIT.equals(prefs.touchLayout)
                    ? SnakesUi.HexBarButton.Style.PRIMARY : SnakesUi.HexBarButton.Style.SECONDARY);
            btnLaySwipe.setStyle(GamePrefs.LAYOUT_SWIPE.equals(prefs.touchLayout)
                    ? SnakesUi.HexBarButton.Style.PRIMARY : SnakesUi.HexBarButton.Style.SECONDARY);

            if (GamePrefs.LAYOUT_SPLIT.equals(prefs.touchLayout)) {
                layoutHint.setText("Large two-thumb Left & Right steer paddles (D-pad in menus)");
            } else if (GamePrefs.LAYOUT_SWIPE.equals(prefs.touchLayout)) {
                layoutHint.setText(prefs.ctrlSteerMode == GamePrefs.STEER_RELATIVE
                        ? "Enlarged viewport — tap left/right side or swipe to turn"
                        : "Enlarged viewport — slide or flick anywhere in 4 directions");
            } else {
                layoutHint.setText("Classic D-pad & action cluster");
            }

            btnAuto.setStyle(GamePrefs.TOUCH_AUTO.equals(prefs.touchMode)
                    ? SnakesUi.HexBarButton.Style.PRIMARY : SnakesUi.HexBarButton.Style.SECONDARY);
            btnAlways.setStyle(GamePrefs.TOUCH_ALWAYS.equals(prefs.touchMode)
                    ? SnakesUi.HexBarButton.Style.PRIMARY : SnakesUi.HexBarButton.Style.SECONDARY);
            btnHide.setStyle(GamePrefs.TOUCH_HIDDEN.equals(prefs.touchMode)
                    ? SnakesUi.HexBarButton.Style.PRIMARY : SnakesUi.HexBarButton.Style.SECONDARY);
        };
        syncControlsRef[0] = syncControlsUi;
        syncControlsUi.run();

        // Preset Click Listeners
        btnPreOrig.setOnClickListener(v -> {
            prefs.applyPresetOriginal();
            syncControlsUi.run();
            applyLivePrefs();
        });
        btnPreCrisp.setOnClickListener(v -> {
            prefs.applyPresetCrisp();
            syncControlsUi.run();
            applyLivePrefs();
        });
        btnPreArcade.setOnClickListener(v -> {
            prefs.applyPresetArcade();
            if (GamePrefs.LAYOUT_SPLIT.equals(prefs.touchLayout)) {
                prefs.touchLayout = GamePrefs.LAYOUT_DPAD;
            }
            syncControlsUi.run();
            applyLivePrefs();
        });

        // Steering Mode Click Listeners
        btnSteerRel.setOnClickListener(v -> {
            prefs.ctrlSteerMode = GamePrefs.STEER_RELATIVE;
            syncControlsUi.run();
            applyLivePrefs();
        });
        btnSteerFixed.setOnClickListener(v -> {
            prefs.ctrlSteerMode = GamePrefs.STEER_4WAY_FIXED;
            if (GamePrefs.LAYOUT_SPLIT.equals(prefs.touchLayout)) {
                prefs.touchLayout = GamePrefs.LAYOUT_DPAD;
            }
            syncControlsUi.run();
            applyLivePrefs();
        });
        btnSteerChase.setOnClickListener(v -> {
            prefs.ctrlSteerMode = GamePrefs.STEER_4WAY_CHASE;
            syncControlsUi.run();
            applyLivePrefs();
        });

        // Grace Click Listeners
        btnGrace0.setOnClickListener(v -> {
            prefs.ctrlCornerGrace = 0;
            syncControlsUi.run();
            applyLivePrefs();
        });
        btnGrace1.setOnClickListener(v -> {
            prefs.ctrlCornerGrace = 1;
            syncControlsUi.run();
            applyLivePrefs();
        });
        btnGrace2.setOnClickListener(v -> {
            prefs.ctrlCornerGrace = 2;
            syncControlsUi.run();
            applyLivePrefs();
        });

        // Touch Layout Click Listeners
        btnLayDpad.setOnClickListener(v -> {
            prefs.touchLayout = GamePrefs.LAYOUT_DPAD;
            syncControlsUi.run();
            applyLivePrefs();
        });
        btnLaySplit.setOnClickListener(v -> {
            prefs.touchLayout = GamePrefs.LAYOUT_SPLIT;
            if (prefs.ctrlSteerMode == GamePrefs.STEER_4WAY_FIXED) {
                prefs.ctrlSteerMode = GamePrefs.STEER_RELATIVE;
            }
            syncControlsUi.run();
            applyLivePrefs();
        });
        btnLaySwipe.setOnClickListener(v -> {
            prefs.touchLayout = GamePrefs.LAYOUT_SWIPE;
            syncControlsUi.run();
            applyLivePrefs();
        });

        // On-Screen Controls Visibility Click Listeners
        btnAuto.setOnClickListener(v -> {
            prefs.touchMode = GamePrefs.TOUCH_AUTO;
            syncControlsUi.run();
            applyLivePrefs();
        });
        btnAlways.setOnClickListener(v -> {
            prefs.touchMode = GamePrefs.TOUCH_ALWAYS;
            syncControlsUi.run();
            applyLivePrefs();
        });
        btnHide.setOnClickListener(v -> {
            prefs.touchMode = GamePrefs.TOUCH_HIDDEN;
            syncControlsUi.run();
            applyLivePrefs();
        });

        // ==================== TAB 2: DISPLAY & AUDIO ====================
        LinearLayout displayTab = new LinearLayout(this);
        displayTab.setOrientation(LinearLayout.VERTICAL);
        displayTab.setVisibility(View.GONE);
        tabHost.addView(displayTab);

        displayTab.addView(new SnakesUi.ToggleRow(this, "Skip Intro Logos",
                "Boot straight to menu on next launch", prefs.skipIntro, v -> {
            prefs.skipIntro = v;
            prefs.save(this);
        }));
        displayTab.addView(SnakesUi.makeDivider(this));

        displayTab.addView(new SnakesUi.ToggleRow(this, "HD OpenGL Renderer", null, prefs.hdRenderer, v -> {
            prefs.hdRenderer = v;
            applyLivePrefs();
        }));
        displayTab.addView(SnakesUi.makeDivider(this));

        displayTab.addView(new SnakesUi.ToggleRow(this, "Widescreen Landscape", null, prefs.widescreen, v -> {
            prefs.widescreen = v;
            applyLivePrefs();
        }));
        displayTab.addView(SnakesUi.makeDivider(this));

        displayTab.addView(new SnakesUi.ToggleRow(this, "High-FPS Interpolation", null, prefs.highFps, v -> {
            prefs.highFps = v;
            applyLivePrefs();
        }));
        displayTab.addView(SnakesUi.makeDivider(this));

        displayTab.addView(new SnakesUi.ToggleRow(this, "Horizon Fog & Wrap", null, prefs.hdFog, v -> {
            prefs.hdFog = v;
            applyLivePrefs();
        }));
        displayTab.addView(SnakesUi.makeDivider(this));

        displayTab.addView(new SnakesUi.ToggleRow(this, "HD Lighting & Backdrop",
                "Smooth 24-bit sheen, cyber-glass tiles & starfield", prefs.hdShaders, v -> {
            prefs.hdShaders = v;
            applyLivePrefs();
        }));
        displayTab.addView(SnakesUi.makeDivider(this));

        displayTab.addView(new SnakesUi.ToggleRow(this, "Neon Bloom",
                "Dual-scale screen-blended glow on lit 3D neon", prefs.hdBloom, v -> {
            prefs.hdBloom = v;
            applyLivePrefs();
        }));
        displayTab.addView(SnakesUi.makeDivider(this));

        displayTab.addView(SnakesUi.makeSectionLabel(this, "ANTI-ALIASING (MSAA)", 10, 6));
        SnakesUi.HexBarButton btnMsaa0 = makeSegBtn("Off", 34f);
        SnakesUi.HexBarButton btnMsaa2 = makeSegBtn("2x", 34f);
        SnakesUi.HexBarButton btnMsaa4 = makeSegBtn("4x", 34f);
        Runnable syncMsaaBtns = () -> {
            btnMsaa0.setStyle(prefs.msaaSamples == 0
                    ? SnakesUi.HexBarButton.Style.PRIMARY : SnakesUi.HexBarButton.Style.SECONDARY);
            btnMsaa2.setStyle(prefs.msaaSamples == 2
                    ? SnakesUi.HexBarButton.Style.PRIMARY : SnakesUi.HexBarButton.Style.SECONDARY);
            btnMsaa4.setStyle(prefs.msaaSamples >= 4
                    ? SnakesUi.HexBarButton.Style.PRIMARY : SnakesUi.HexBarButton.Style.SECONDARY);
        };
        syncMsaaBtns.run();
        btnMsaa0.setOnClickListener(v -> {
            prefs.msaaSamples = 0;
            syncMsaaBtns.run();
            applyLivePrefs();
        });
        btnMsaa2.setOnClickListener(v -> {
            prefs.msaaSamples = 2;
            syncMsaaBtns.run();
            applyLivePrefs();
        });
        btnMsaa4.setOnClickListener(v -> {
            prefs.msaaSamples = 4;
            syncMsaaBtns.run();
            applyLivePrefs();
        });
        LinearLayout msaaRow = makeSegRow(btnMsaa0, btnMsaa2, btnMsaa4);
        LinearLayout.LayoutParams msaaLp = new LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT);
        msaaLp.bottomMargin = dp(8);
        displayTab.addView(msaaRow, msaaLp);
        displayTab.addView(SnakesUi.makeDivider(this));

        displayTab.addView(new SnakesUi.ToggleRow(this, "FPS & Frame-Time HUD",
                "Compact counter at bottom center", prefs.showFps, v -> {
            prefs.showFps = v;
            applyLivePrefs();
        }));
        displayTab.addView(SnakesUi.makeDivider(this));

        displayTab.addView(new SnakesUi.ToggleRow(this, "HD Vector Fonts", null, prefs.hdFont, v -> {
            prefs.hdFont = v;
            applyLivePrefs();
        }));
        displayTab.addView(SnakesUi.makeDivider(this));

        displayTab.addView(SnakesUi.makeSectionLabel(this, "2D SPRITE UPSCALING", 10, 6));
        SnakesUi.HexBarButton btnSprPx     = makeSegBtn("Pixel", 34f);
        SnakesUi.HexBarButton btnSprSmooth = makeSegBtn("Smooth", 34f);
        SnakesUi.HexBarButton btnSprXbrz   = makeSegBtn("4xBRZ", 34f);
        Runnable syncSprBtns = () -> {
            btnSprPx.setStyle(prefs.hdSprites == GamePrefs.SPRITES_PIXEL
                    ? SnakesUi.HexBarButton.Style.PRIMARY : SnakesUi.HexBarButton.Style.SECONDARY);
            btnSprSmooth.setStyle(prefs.hdSprites == GamePrefs.SPRITES_SMOOTH
                    ? SnakesUi.HexBarButton.Style.PRIMARY : SnakesUi.HexBarButton.Style.SECONDARY);
            btnSprXbrz.setStyle(prefs.hdSprites >= GamePrefs.SPRITES_XBRZ
                    ? SnakesUi.HexBarButton.Style.PRIMARY : SnakesUi.HexBarButton.Style.SECONDARY);
        };
        syncSprBtns.run();
        btnSprPx.setOnClickListener(v -> {
            prefs.hdSprites = GamePrefs.SPRITES_PIXEL;
            syncSprBtns.run();
            applyLivePrefs();
        });
        btnSprSmooth.setOnClickListener(v -> {
            prefs.hdSprites = GamePrefs.SPRITES_SMOOTH;
            syncSprBtns.run();
            applyLivePrefs();
        });
        btnSprXbrz.setOnClickListener(v -> {
            prefs.hdSprites = GamePrefs.SPRITES_XBRZ;
            syncSprBtns.run();
            applyLivePrefs();
        });
        LinearLayout sprRow = makeSegRow(btnSprPx, btnSprSmooth, btnSprXbrz);
        LinearLayout.LayoutParams sprLp = new LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT);
        sprLp.bottomMargin = dp(8);
        displayTab.addView(sprRow, sprLp);
        displayTab.addView(SnakesUi.makeDivider(this));

        displayTab.addView(SnakesUi.makeSectionLabel(this, "AUDIO", 10, 2));

        displayTab.addView(new SnakesUi.ToggleRow(this, "HD 44.1 kHz Stereo Audio",
                "15-voice stereo mixer, exciter & smooth resampling", prefs.hqAudio, v -> {
            prefs.hqAudio = v;
            applyLivePrefs();
        }));
        displayTab.addView(SnakesUi.makeDivider(this));

        displayTab.addView(new SnakesUi.ToggleRow(this, "Studio Space Reverb",
                "Cyber-arcade stereo room ambience (HD audio)", prefs.audioReverb, v -> {
            prefs.audioReverb = v;
            applyLivePrefs();
        }));
        displayTab.addView(SnakesUi.makeDivider(this));

        TextView volLabel = new TextView(this);
        volLabel.setText(prefs.audioVolume <= 0
                ? "Master Volume: Muted"
                : "Master Volume: " + prefs.audioVolume + "%");
        volLabel.setTextColor(SnakesUi.TEXT_WHITE);
        volLabel.setTextSize(13.5f);
        volLabel.setTypeface(SnakesUi.mediumTypeface());
        volLabel.setPadding(dp(4), dp(8), dp(4), dp(0));
        displayTab.addView(volLabel);

        TextView volSub = makeHintText();
        volSub.setText("0% mutes game audio and lets background music or podcasts keep playing");
        volSub.setPadding(dp(4), dp(1), dp(4), dp(2));
        displayTab.addView(volSub);

        SnakesUi.EvolverSlider volSlider = new SnakesUi.EvolverSlider(
                this, 0, 100, prefs.audioVolume, (val, finalCommit) -> {
            prefs.audioVolume = val;
            volLabel.setText(val <= 0 ? "Master Volume: Muted" : "Master Volume: " + val + "%");
            prefs.pushToNative();
            syncAudioFocus();
            if (finalCommit) {
                prefs.save(SnakesGameActivity.this);
            }
        });
        displayTab.addView(volSlider);

        // Tab Switching Logic
        Runnable selectControlsTab = () -> {
            controlsTab.setVisibility(View.VISIBLE);
            displayTab.setVisibility(View.GONE);
            tabControls.setStyle(SnakesUi.HexBarButton.Style.PRIMARY);
            tabDisplay.setStyle(SnakesUi.HexBarButton.Style.SECONDARY);
            scroll.scrollTo(0, 0);
        };
        Runnable selectDisplayTab = () -> {
            controlsTab.setVisibility(View.GONE);
            displayTab.setVisibility(View.VISIBLE);
            tabControls.setStyle(SnakesUi.HexBarButton.Style.SECONDARY);
            tabDisplay.setStyle(SnakesUi.HexBarButton.Style.PRIMARY);
            scroll.scrollTo(0, 0);
        };
        selectControlsTab.run();
        tabControls.setOnClickListener(v -> selectControlsTab.run());
        tabDisplay.setOnClickListener(v -> selectDisplayTab.run());

        // Footer Action Buttons
        LinearLayout actions = new LinearLayout(this);
        actions.setOrientation(LinearLayout.HORIZONTAL);
        actions.setPadding(0, dp(12), 0, 0);

        SnakesUi.HexBarButton btnSetup = new SnakesUi.HexBarButton(
                this, "Game Files", SnakesUi.HexBarButton.Style.SECONDARY);
        btnSetup.setShowRails(false);
        btnSetup.setBarHeightDp(40f);
        btnSetup.setOnClickListener(v -> {
            dlg.dismiss();
            returnToLauncherSetup();
        });
        LinearLayout.LayoutParams lpSetup = new LinearLayout.LayoutParams(0, ViewGroup.LayoutParams.WRAP_CONTENT, 1f);
        lpSetup.setMarginEnd(dp(8));
        actions.addView(btnSetup, lpSetup);

        SnakesUi.HexBarButton btnResume = new SnakesUi.HexBarButton(
                this, "Resume", SnakesUi.HexBarButton.Style.PRIMARY);
        btnResume.setShowRails(false);
        btnResume.setBarHeightDp(40f);
        btnResume.setOnClickListener(v -> dlg.dismiss());
        LinearLayout.LayoutParams lpRes = new LinearLayout.LayoutParams(0, ViewGroup.LayoutParams.WRAP_CONTENT, 1f);
        actions.addView(btnResume, lpRes);

        frame.addView(actions);

        dlg.setContentView(frame);
        dlg.setOnKeyListener((d, keyCode, event) -> {
            if (keyCode == KeyEvent.KEYCODE_BUTTON_B && event.getAction() == KeyEvent.ACTION_UP) {
                d.dismiss();
                return true;
            }
            return false;
        });
        dlg.setOnDismissListener(d -> {
            if (!mBrokenLibraries) {
                try {
                    SnakesNative.nativeSetSettingsPaused(false);
                } catch (UnsatisfiedLinkError ignored) {
                }
            }
            applyImmersiveMode();
        });
        settingsDialog = dlg;
        if (!mBrokenLibraries) {
            try {
                SnakesNative.nativeSetSettingsPaused(true);
            } catch (UnsatisfiedLinkError ignored) {
            }
        }
        dlg.show();
        if (dlg.getWindow() != null) {
            int screenW = getResources().getDisplayMetrics().widthPixels;
            int screenH = getResources().getDisplayMetrics().heightPixels;
            int dlgW = Math.min(screenW - dp(24), dp(460));
            int dlgH = Math.min(screenH - dp(32), dp(620));
            dlg.getWindow().setLayout(dlgW, dlgH);
        }
    }

    private void applyLivePrefs() {
        prefs.save(this);
        prefs.pushToNative();
        syncTouchOverlay();
    }

    private void returnToLauncherSetup() {
        if (!mBrokenLibraries) {
            try {
                SnakesNative.nativeSetSettingsPaused(false);
            } catch (UnsatisfiedLinkError ignored) {
            }
        }
        SnakesNative.nativeRequestQuit();
        Intent i = new Intent(this, LauncherActivity.class);
        i.putExtra(LauncherActivity.EXTRA_STAY_IN_SETUP, true);
        i.putExtra(LauncherActivity.EXTRA_INITIAL_PAGE, "files");
        i.addFlags(Intent.FLAG_ACTIVITY_CLEAR_TOP | Intent.FLAG_ACTIVITY_NEW_TASK);
        startActivity(i);
        finish();
    }
}
