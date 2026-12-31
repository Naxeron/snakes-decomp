package com.snakesdecomp.android;

import android.app.AlertDialog;
import android.content.Intent;
import android.content.res.Configuration;
import android.graphics.Color;
import android.graphics.Typeface;
import android.hardware.input.InputManager;
import android.os.Build;
import android.os.Bundle;
import android.util.TypedValue;
import android.view.Gravity;
import android.view.InputDevice;
import android.view.KeyEvent;
import android.view.View;
import android.view.ViewGroup;
import android.view.WindowInsets;
import android.view.WindowInsetsController;
import android.view.WindowManager;
import android.widget.Button;
import android.widget.LinearLayout;
import android.widget.RadioButton;
import android.widget.RadioGroup;
import android.widget.RelativeLayout;
import android.widget.ScrollView;
import android.widget.SeekBar;
import android.widget.Switch;
import android.widget.TextView;

import org.libsdl.app.SDLActivity;

/**
 * Native SDL3 gameplay activity running in an isolated ":game" process so returning to setup
 * or relaunching always starts with clean C runtime state.
 * Supports seamless Portrait <-> Landscape rotation, multi-touch overlay, Bluetooth/USB gamepads,
 * and a live in-game HD settings dialog.
 */
public final class SnakesGameActivity extends SDLActivity
        implements TouchOverlayView.Listener, InputManager.InputDeviceListener {

    private GamePrefs prefs;
    private TouchOverlayView touchOverlay;
    private InputManager inputManager;
    private AlertDialog settingsDialog;
    private boolean hasPhysicalGamepad = false;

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

        super.onCreate(savedInstanceState);

        applyImmersiveMode();

        // Mount our adaptive multi-touch overlay directly on top of SDLActivity's mLayout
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
    protected void onPause() {
        if (touchOverlay != null) {
            touchOverlay.releaseAllTrackedKeys();
        }
        super.onPause();
    }

    @Override
    protected void onDestroy() {
        if (settingsDialog != null && settingsDialog.isShowing()) {
            settingsDialog.dismiss();
        }
        if (inputManager != null) {
            inputManager.unregisterInputDeviceListener(this);
        }
        super.onDestroy();
        // Isolated ":game" process: exit cleanly so relaunching starts fresh SDL3 & C runtime state
        android.os.Process.killProcess(android.os.Process.myPid());
    }

    @Override
    public boolean dispatchKeyEvent(KeyEvent event) {
        // Map Android system Back button cleanly to Symbian Right Softkey (Back / Pause)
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
        touchOverlay.applyPrefs(show, prefs.touchOpacity, prefs.haptics);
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

    private int dp(int v) {
        return Math.round(TypedValue.applyDimension(
                TypedValue.COMPLEX_UNIT_DIP, v, getResources().getDisplayMetrics()));
    }

    private void showInGameSettingsDialog() {
        if (settingsDialog != null && settingsDialog.isShowing()) return;

        ScrollView scroll = new ScrollView(this);
        scroll.setBackgroundColor(Color.rgb(16, 23, 35));

        LinearLayout root = new LinearLayout(this);
        root.setOrientation(LinearLayout.VERTICAL);
        int pad = dp(18);
        root.setPadding(pad, dp(14), pad, dp(14));
        scroll.addView(root);

        TextView header = new TextView(this);
        header.setText("SNAKES HD — OPTIONS");
        header.setTextColor(Color.rgb(46, 232, 108));
        header.setTextSize(16f);
        header.setTypeface(Typeface.DEFAULT_BOLD);
        header.setPadding(0, 0, 0, dp(10));
        root.addView(header);

        addToggle(root, "HD OpenGL ES 3.0 Renderer", prefs.hdRenderer, v -> {
            prefs.hdRenderer = v;
            applyLivePrefs();
        });
        addToggle(root, "Widescreen in Landscape", prefs.widescreen, v -> {
            prefs.widescreen = v;
            applyLivePrefs();
        });
        addToggle(root, "High-FPS 3D Interpolation", prefs.highFps, v -> {
            prefs.highFps = v;
            applyLivePrefs();
        });
        addToggle(root, "GPU Horizon Fog & Seamless Wrap", prefs.hdFog, v -> {
            prefs.hdFog = v;
            applyLivePrefs();
        });
        addToggle(root, "HD FreeType Fonts", prefs.hdFont, v -> {
            prefs.hdFont = v;
            applyLivePrefs();
        });
        addToggle(root, "44.1 kHz Stereo Audio", prefs.hqAudio, v -> {
            prefs.hqAudio = v;
            applyLivePrefs();
        });
        addToggle(root, "Smooth 2D Sprites", prefs.smoothSprites, v -> {
            prefs.smoothSprites = v;
            applyLivePrefs();
        });
        addToggle(root, "Touch Haptic Feedback", prefs.haptics, v -> {
            prefs.haptics = v;
            prefs.save(this);
            syncTouchOverlay();
        });

        TextView touchHdr = new TextView(this);
        touchHdr.setText("On-Screen Controls");
        touchHdr.setTextColor(Color.rgb(180, 198, 220));
        touchHdr.setTextSize(13f);
        touchHdr.setTypeface(Typeface.DEFAULT_BOLD);
        touchHdr.setPadding(0, dp(12), 0, dp(4));
        root.addView(touchHdr);

        RadioGroup rg = new RadioGroup(this);
        rg.setOrientation(LinearLayout.HORIZONTAL);
        RadioButton rbAuto = makeRadio("Auto (hide on gamepad)", GamePrefs.TOUCH_AUTO.equals(prefs.touchMode));
        RadioButton rbAlways = makeRadio("Always", GamePrefs.TOUCH_ALWAYS.equals(prefs.touchMode));
        RadioButton rbHidden = makeRadio("Hide", GamePrefs.TOUCH_HIDDEN.equals(prefs.touchMode));
        rg.addView(rbAuto);
        rg.addView(rbAlways);
        rg.addView(rbHidden);
        rg.setOnCheckedChangeListener((group, checkedId) -> {
            if (checkedId == rbAlways.getId()) prefs.touchMode = GamePrefs.TOUCH_ALWAYS;
            else if (checkedId == rbHidden.getId()) prefs.touchMode = GamePrefs.TOUCH_HIDDEN;
            else prefs.touchMode = GamePrefs.TOUCH_AUTO;
            prefs.save(this);
            syncTouchOverlay();
        });
        root.addView(rg);

        TextView opLabel = new TextView(this);
        opLabel.setText("Landscape Control Opacity: " + prefs.touchOpacity + "%");
        opLabel.setTextColor(Color.rgb(180, 198, 220));
        opLabel.setTextSize(13f);
        opLabel.setPadding(0, dp(10), 0, dp(4));
        root.addView(opLabel);

        SeekBar seek = new SeekBar(this);
        seek.setMax(70); // 30..100
        seek.setProgress(prefs.touchOpacity - 30);
        seek.setOnSeekBarChangeListener(new SeekBar.OnSeekBarChangeListener() {
            @Override
            public void onProgressChanged(SeekBar seekBar, int progress, boolean fromUser) {
                prefs.touchOpacity = 30 + progress;
                opLabel.setText("Landscape Control Opacity: " + prefs.touchOpacity + "%");
                syncTouchOverlay();
            }

            @Override
            public void onStartTrackingTouch(SeekBar seekBar) {}

            @Override
            public void onStopTrackingTouch(SeekBar seekBar) {
                prefs.save(SnakesGameActivity.this);
            }
        });
        root.addView(seek);

        LinearLayout actions = new LinearLayout(this);
        actions.setOrientation(LinearLayout.HORIZONTAL);
        actions.setGravity(Gravity.END);
        actions.setPadding(0, dp(16), 0, dp(4));

        Button btnSetup = new Button(this);
        btnSetup.setText("Manage Files");
        btnSetup.setAllCaps(false);
        btnSetup.setTextColor(Color.rgb(255, 196, 110));
        btnSetup.setBackgroundColor(Color.rgb(28, 38, 56));
        LinearLayout.LayoutParams lpSetup = new LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.WRAP_CONTENT, ViewGroup.LayoutParams.WRAP_CONTENT);
        lpSetup.setMarginEnd(dp(10));
        btnSetup.setLayoutParams(lpSetup);
        btnSetup.setOnClickListener(v -> {
            if (settingsDialog != null) settingsDialog.dismiss();
            returnToLauncherSetup();
        });
        actions.addView(btnSetup);

        Button btnResume = new Button(this);
        btnResume.setText("Resume");
        btnResume.setAllCaps(false);
        btnResume.setTextColor(Color.rgb(7, 23, 13));
        btnResume.setBackgroundColor(Color.rgb(46, 232, 108));
        btnResume.setOnClickListener(v -> {
            if (settingsDialog != null) settingsDialog.dismiss();
        });
        actions.addView(btnResume);

        root.addView(actions);

        settingsDialog = new AlertDialog.Builder(this, android.R.style.Theme_DeviceDefault_Dialog)
                .setView(scroll)
                .create();
        settingsDialog.setOnDismissListener(d -> applyImmersiveMode());
        settingsDialog.show();
    }

    private interface BoolConsumer {
        void accept(boolean value);
    }

    private void addToggle(LinearLayout parent, String label, boolean initial, BoolConsumer onChange) {
        Switch sw = new Switch(this);
        sw.setText(label);
        sw.setTextColor(Color.rgb(236, 242, 249));
        sw.setTextSize(14f);
        sw.setChecked(initial);
        sw.setPadding(0, dp(6), 0, dp(6));
        sw.setOnCheckedChangeListener((btn, isChecked) -> onChange.accept(isChecked));
        parent.addView(sw);
    }

    private RadioButton makeRadio(String text, boolean checked) {
        RadioButton rb = new RadioButton(this);
        rb.setId(View.generateViewId());
        rb.setText(text);
        rb.setTextColor(Color.rgb(228, 236, 246));
        rb.setTextSize(12.5f);
        rb.setChecked(checked);
        rb.setPadding(0, 0, dp(8), 0);
        return rb;
    }

    private void applyLivePrefs() {
        prefs.save(this);
        prefs.pushToNative();
    }

    private void returnToLauncherSetup() {
        SnakesNative.nativeRequestQuit();
        Intent i = new Intent(this, LauncherActivity.class);
        i.putExtra(LauncherActivity.EXTRA_STAY_IN_SETUP, true);
        i.addFlags(Intent.FLAG_ACTIVITY_CLEAR_TOP | Intent.FLAG_ACTIVITY_NEW_TASK);
        startActivity(i);
        finish();
    }
}
