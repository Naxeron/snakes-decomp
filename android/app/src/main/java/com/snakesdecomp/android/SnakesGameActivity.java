package com.snakesdecomp.android;

import android.app.Dialog;
import android.content.Intent;
import android.content.res.Configuration;
import android.graphics.Color;
import android.graphics.Typeface;
import android.graphics.drawable.ColorDrawable;
import android.hardware.input.InputManager;
import android.os.Build;
import android.os.Bundle;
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
 * Bluetooth/USB gamepads, and a custom Snakes wireframe in-game options overlay.
 */
public final class SnakesGameActivity extends SDLActivity
        implements TouchOverlayView.Listener, InputManager.InputDeviceListener {

    private GamePrefs prefs;
    private TouchOverlayView touchOverlay;
    private InputManager inputManager;
    private Dialog settingsDialog;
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

    private int dp(float v) {
        return SnakesUi.dp(this, v);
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
                this, Color.argb(244, 6, 6, 26), SnakesUi.HEX_GLOW, SnakesUi.HEX_GLOW_BRIGHT, 14f));
        frame.setPadding(dp(16), dp(14), dp(16), dp(14));

        TextView header = new TextView(this);
        header.setText("SNAKES HD  //  OPTIONS");
        header.setGravity(Gravity.CENTER);
        header.setTextColor(SnakesUi.TEXT_WHITE);
        header.setTextSize(15f);
        header.setTypeface(Typeface.DEFAULT_BOLD);
        header.setLetterSpacing(0.10f);
        header.setPadding(0, 0, 0, dp(8));
        frame.addView(header);

        View topRail = new View(this);
        topRail.setBackgroundColor(SnakesUi.HEX_STROKE);
        LinearLayout.LayoutParams railLp = new LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, dp(1.5f));
        railLp.bottomMargin = dp(8);
        frame.addView(topRail, railLp);

        ScrollView scroll = new ScrollView(this);
        scroll.setVerticalScrollBarEnabled(false);
        LinearLayout.LayoutParams scrollLp = new LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, 0, 1f);
        frame.addView(scroll, scrollLp);

        LinearLayout root = new LinearLayout(this);
        root.setOrientation(LinearLayout.VERTICAL);
        scroll.addView(root);

        root.addView(new SnakesUi.ToggleRow(this, "Skip Intro Logos",
                "Boot straight to menu on next launch", prefs.skipIntro, v -> {
            prefs.skipIntro = v;
            prefs.save(this);
        }));
        root.addView(SnakesUi.makeDivider(this));

        root.addView(new SnakesUi.ToggleRow(this, "HD OpenGL ES 3.0 Renderer", null, prefs.hdRenderer, v -> {
            prefs.hdRenderer = v;
            applyLivePrefs();
        }));
        root.addView(SnakesUi.makeDivider(this));

        root.addView(new SnakesUi.ToggleRow(this, "Widescreen in Landscape", null, prefs.widescreen, v -> {
            prefs.widescreen = v;
            applyLivePrefs();
        }));
        root.addView(SnakesUi.makeDivider(this));

        root.addView(new SnakesUi.ToggleRow(this, "High-FPS 3D Interpolation", null, prefs.highFps, v -> {
            prefs.highFps = v;
            applyLivePrefs();
        }));
        root.addView(SnakesUi.makeDivider(this));

        root.addView(new SnakesUi.ToggleRow(this, "GPU Horizon Fog & Wrap", null, prefs.hdFog, v -> {
            prefs.hdFog = v;
            applyLivePrefs();
        }));
        root.addView(SnakesUi.makeDivider(this));

        root.addView(new SnakesUi.ToggleRow(this, "HD FreeType Fonts", null, prefs.hdFont, v -> {
            prefs.hdFont = v;
            applyLivePrefs();
        }));
        root.addView(SnakesUi.makeDivider(this));

        root.addView(new SnakesUi.ToggleRow(this, "44.1 kHz Stereo Audio", null, prefs.hqAudio, v -> {
            prefs.hqAudio = v;
            applyLivePrefs();
        }));
        root.addView(SnakesUi.makeDivider(this));

        root.addView(new SnakesUi.ToggleRow(this, "Smooth 2D Sprites", null, prefs.smoothSprites, v -> {
            prefs.smoothSprites = v;
            applyLivePrefs();
        }));
        root.addView(SnakesUi.makeDivider(this));

        root.addView(new SnakesUi.ToggleRow(this, "Touch Haptic Feedback", null, prefs.haptics, v -> {
            prefs.haptics = v;
            prefs.save(this);
            syncTouchOverlay();
        }));

        // On-Screen Controls Mode Selector (3 Snakes hex buttons)
        TextView touchHdr = new TextView(this);
        touchHdr.setText("ON-SCREEN CONTROLS");
        touchHdr.setTextColor(SnakesUi.TEXT_PERIWINKLE);
        touchHdr.setTextSize(11.5f);
        touchHdr.setTypeface(Typeface.DEFAULT_BOLD);
        touchHdr.setLetterSpacing(0.10f);
        touchHdr.setPadding(dp(4), dp(12), 0, dp(6));
        root.addView(touchHdr);

        LinearLayout modeRow = new LinearLayout(this);
        modeRow.setOrientation(LinearLayout.HORIZONTAL);
        SnakesUi.HexBarButton btnAuto = new SnakesUi.HexBarButton(this, "AUTO", SnakesUi.HexBarButton.Style.SECONDARY);
        SnakesUi.HexBarButton btnAlways = new SnakesUi.HexBarButton(this, "ALWAYS", SnakesUi.HexBarButton.Style.SECONDARY);
        SnakesUi.HexBarButton btnHide = new SnakesUi.HexBarButton(this, "HIDE", SnakesUi.HexBarButton.Style.SECONDARY);
        btnAuto.setShowRails(false);   btnAuto.setBarHeightDp(34f);
        btnAlways.setShowRails(false); btnAlways.setBarHeightDp(34f);
        btnHide.setShowRails(false);   btnHide.setBarHeightDp(34f);

        Runnable refreshModes = () -> {
            btnAuto.setStyle(GamePrefs.TOUCH_AUTO.equals(prefs.touchMode)
                    ? SnakesUi.HexBarButton.Style.PRIMARY : SnakesUi.HexBarButton.Style.SECONDARY);
            btnAlways.setStyle(GamePrefs.TOUCH_ALWAYS.equals(prefs.touchMode)
                    ? SnakesUi.HexBarButton.Style.PRIMARY : SnakesUi.HexBarButton.Style.SECONDARY);
            btnHide.setStyle(GamePrefs.TOUCH_HIDDEN.equals(prefs.touchMode)
                    ? SnakesUi.HexBarButton.Style.PRIMARY : SnakesUi.HexBarButton.Style.SECONDARY);
        };
        refreshModes.run();

        btnAuto.setOnClickListener(v -> {
            prefs.touchMode = GamePrefs.TOUCH_AUTO;
            prefs.save(this);
            syncTouchOverlay();
            refreshModes.run();
        });
        btnAlways.setOnClickListener(v -> {
            prefs.touchMode = GamePrefs.TOUCH_ALWAYS;
            prefs.save(this);
            syncTouchOverlay();
            refreshModes.run();
        });
        btnHide.setOnClickListener(v -> {
            prefs.touchMode = GamePrefs.TOUCH_HIDDEN;
            prefs.save(this);
            syncTouchOverlay();
            refreshModes.run();
        });

        LinearLayout.LayoutParams segLp1 = new LinearLayout.LayoutParams(0, ViewGroup.LayoutParams.WRAP_CONTENT, 1f);
        segLp1.setMarginEnd(dp(4));
        LinearLayout.LayoutParams segLp2 = new LinearLayout.LayoutParams(0, ViewGroup.LayoutParams.WRAP_CONTENT, 1f);
        segLp2.setMarginEnd(dp(4));
        LinearLayout.LayoutParams segLp3 = new LinearLayout.LayoutParams(0, ViewGroup.LayoutParams.WRAP_CONTENT, 1f);
        modeRow.addView(btnAuto, segLp1);
        modeRow.addView(btnAlways, segLp2);
        modeRow.addView(btnHide, segLp3);
        root.addView(modeRow);

        // Landscape Opacity Evolver Slider
        TextView opLabel = new TextView(this);
        opLabel.setText("LANDSCAPE OPACITY: " + prefs.touchOpacity + "%");
        opLabel.setTextColor(SnakesUi.TEXT_PERIWINKLE);
        opLabel.setTextSize(11.5f);
        opLabel.setTypeface(Typeface.DEFAULT_BOLD);
        opLabel.setLetterSpacing(0.10f);
        opLabel.setPadding(dp(4), dp(12), 0, dp(2));
        root.addView(opLabel);

        SnakesUi.EvolverSlider slider = new SnakesUi.EvolverSlider(
                this, 30, 100, prefs.touchOpacity, (val, finalCommit) -> {
            prefs.touchOpacity = val;
            opLabel.setText("LANDSCAPE OPACITY: " + val + "%");
            syncTouchOverlay();
            if (finalCommit) {
                prefs.save(SnakesGameActivity.this);
            }
        });
        root.addView(slider);

        // Footer Hex-Rail Action Buttons
        LinearLayout actions = new LinearLayout(this);
        actions.setOrientation(LinearLayout.HORIZONTAL);
        actions.setPadding(0, dp(12), 0, 0);

        SnakesUi.HexBarButton btnSetup = new SnakesUi.HexBarButton(
                this, "Manage Files", SnakesUi.HexBarButton.Style.CYAN);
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
        dlg.setOnDismissListener(d -> applyImmersiveMode());
        settingsDialog = dlg;
        dlg.show();
        if (dlg.getWindow() != null) {
            int screenW = getResources().getDisplayMetrics().widthPixels;
            int screenH = getResources().getDisplayMetrics().heightPixels;
            int dlgW = Math.min(screenW - dp(32), dp(460));
            int dlgH = Math.min(screenH - dp(36), dp(580));
            dlg.getWindow().setLayout(dlgW, dlgH);
        }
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
