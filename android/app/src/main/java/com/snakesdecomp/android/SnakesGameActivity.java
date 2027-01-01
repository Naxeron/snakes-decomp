package com.snakesdecomp.android;

import android.content.ActivityNotFoundException;
import android.content.Intent;
import android.content.res.Configuration;
import android.hardware.input.InputManager;
import android.media.AudioAttributes;
import android.media.AudioFocusRequest;
import android.media.AudioManager;
import android.net.Uri;
import android.os.Build;
import android.os.Bundle;
import android.os.VibrationEffect;
import android.os.Vibrator;
import android.os.VibratorManager;
import android.view.Choreographer;
import android.view.InputDevice;
import android.view.KeyEvent;
import android.view.View;
import android.view.ViewGroup;
import android.view.WindowInsets;
import android.view.WindowInsetsController;
import android.view.WindowManager;
import android.widget.RelativeLayout;

import org.libsdl.app.SDLActivity;

import java.util.concurrent.ExecutorService;
import java.util.concurrent.Executors;

/**
 * Native SDL3 gameplay activity running in an isolated ":game" process so relaunching
 * always starts with clean C runtime state.
 * Supports seamless Portrait <-> Landscape rotation, Snakes-styled multi-touch overlay,
 * Bluetooth/USB gamepads, gameplay haptics, Android Audio Focus, bidirectional sync
 * with the native in-game Options menu, and in-game SAF Game Files & Save Backups.
 */
public final class SnakesGameActivity extends SDLActivity
        implements TouchOverlayView.Listener, InputManager.InputDeviceListener {

    private static final int REQ_EXPORT_SAVES  = 4101;
    private static final int REQ_IMPORT_SAVES  = 4102;
    private static final int REQ_IMPORT_PKG    = 4103;
    private static final int REQ_IMPORT_FOLDER = 4104;

    private final ExecutorService ioExec = Executors.newSingleThreadExecutor();
    private GamePrefs prefs;
    private TouchOverlayView touchOverlay;
    private InputManager inputManager;
    private AudioManager audioManager;
    private AudioFocusRequest audioFocusRequest;
    private Vibrator vibrator;
    private boolean hasPhysicalGamepad = false;
    private boolean nativePollActive = false;
    private boolean hasAudioFocus = false;
    private boolean activityResumed = false;
    private volatile boolean fileIoBusy = false;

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

    private final Choreographer.FrameCallback nativePollCallback = new Choreographer.FrameCallback() {
        @Override
        public void doFrame(long frameTimeNanos) {
            if (!nativePollActive) return;
            if (!mBrokenLibraries && prefs != null) {
                try {
                    if (prefs.haptics) {
                        int ev = SnakesNative.nativePollHapticEvent();
                        if (ev != SnakesNative.HAPTIC_NONE) {
                            triggerGameplayHaptic(ev);
                        }
                    }

                    int[] updatedPrefs = SnakesNative.nativePollSavedPrefs();
                    if (updatedPrefs != null) {
                        prefs.applyFromNativeArray(updatedPrefs);
                        prefs.save(SnakesGameActivity.this);
                        syncTouchOverlay();
                        syncAudioFocus();
                    }

                    int fileAct = SnakesNative.nativePollFileActionRequest();
                    if (fileAct != SnakesNative.FILE_ACT_NONE) {
                        handleNativeFileAction(fileAct);
                        if (!nativePollActive) return;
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

        pushTouchConfigToNative();
        pushFilesStatusToNative(GameDataManager.getCompactStatusLine(this), SnakesNative.FILES_TONE_NORMAL, false);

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

    private void pushTouchConfigToNative() {
        if (mBrokenLibraries || prefs == null) return;
        try {
            prefs.pushTouchToNative();
        } catch (UnsatisfiedLinkError ignored) {
        }
    }

    private void pushFilesStatusToNative(String status, int tone, boolean reloadSaves) {
        if (mBrokenLibraries || status == null) return;
        try {
            SnakesNative.nativeSetFilesStatus(status, tone, reloadSaves);
        } catch (UnsatisfiedLinkError ignored) {
        }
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

    private void startNativePolling() {
        if (nativePollActive) return;
        nativePollActive = true;
        Choreographer.getInstance().postFrameCallback(nativePollCallback);
    }

    private void stopNativePolling() {
        if (!nativePollActive) return;
        nativePollActive = false;
        Choreographer.getInstance().removeFrameCallback(nativePollCallback);
    }

    private void handleNativeFileAction(int act) {
        if (fileIoBusy) return;
        if (touchOverlay != null) {
            touchOverlay.releaseAllTrackedKeys();
        }
        try {
            switch (act) {
                case SnakesNative.FILE_ACT_EXPORT_SAVES: {
                    if (!GameDataManager.hasSaveFiles(this)) {
                        pushFilesStatusToNative("No save files yet", SnakesNative.FILES_TONE_ERROR, false);
                        return;
                    }
                    Intent intent = new Intent(Intent.ACTION_CREATE_DOCUMENT);
                    intent.addCategory(Intent.CATEGORY_OPENABLE);
                    intent.setType("application/zip");
                    intent.putExtra(Intent.EXTRA_TITLE, "snakes-saves-backup.zip");
                    startActivityForResult(intent, REQ_EXPORT_SAVES);
                    break;
                }
                case SnakesNative.FILE_ACT_IMPORT_SAVES: {
                    Intent intent = new Intent(Intent.ACTION_OPEN_DOCUMENT);
                    intent.addCategory(Intent.CATEGORY_OPENABLE);
                    intent.setType("*/*");
                    intent.putExtra(Intent.EXTRA_MIME_TYPES, new String[] { "application/zip", "application/octet-stream", "*/*" });
                    startActivityForResult(intent, REQ_IMPORT_SAVES);
                    break;
                }
                case SnakesNative.FILE_ACT_IMPORT_PKG: {
                    Intent intent = new Intent(Intent.ACTION_OPEN_DOCUMENT);
                    intent.addCategory(Intent.CATEGORY_OPENABLE);
                    intent.setType("*/*");
                    startActivityForResult(intent, REQ_IMPORT_PKG);
                    break;
                }
                case SnakesNative.FILE_ACT_IMPORT_FOLDER: {
                    Intent intent = new Intent(Intent.ACTION_OPEN_DOCUMENT_TREE);
                    startActivityForResult(intent, REQ_IMPORT_FOLDER);
                    break;
                }
                case SnakesNative.FILE_ACT_REMOVE_FILES: {
                    fileIoBusy = true;
                    pushFilesStatusToNative("Removing files...", SnakesNative.FILES_TONE_NORMAL, false);
                    ioExec.execute(() -> {
                        GameDataManager.clearGameData(SnakesGameActivity.this);
                        runOnUiThread(() -> {
                            fileIoBusy = false;
                            relaunchViaLauncher(false);
                        });
                    });
                    break;
                }
                default:
                    break;
            }
        } catch (ActivityNotFoundException e) {
            pushFilesStatusToNative("No file picker found", SnakesNative.FILES_TONE_ERROR, false);
        }
    }

    @Override
    protected void onActivityResult(int requestCode, int resultCode, Intent data) {
        if (requestCode != REQ_EXPORT_SAVES
                && requestCode != REQ_IMPORT_SAVES
                && requestCode != REQ_IMPORT_PKG
                && requestCode != REQ_IMPORT_FOLDER) {
            super.onActivityResult(requestCode, resultCode, data);
            return;
        }
        if (resultCode != RESULT_OK || data == null || data.getData() == null) {
            pushFilesStatusToNative(GameDataManager.getCompactStatusLine(this), SnakesNative.FILES_TONE_NORMAL, false);
            return;
        }
        final Uri uri = data.getData();
        fileIoBusy = true;

        if (requestCode == REQ_EXPORT_SAVES) {
            pushFilesStatusToNative("Exporting saves...", SnakesNative.FILES_TONE_NORMAL, false);
            ioExec.execute(() -> {
                GameDataManager.ImportResult res = GameDataManager.exportSavesZip(SnakesGameActivity.this, uri);
                runOnUiThread(() -> {
                    fileIoBusy = false;
                    if (res.ok) {
                        String msg = "Exported " + res.importedCount + (res.importedCount == 1 ? " save!" : " saves!");
                        pushFilesStatusToNative(msg, SnakesNative.FILES_TONE_OK, false);
                    } else {
                        pushFilesStatusToNative("Export failed", SnakesNative.FILES_TONE_ERROR, false);
                    }
                });
            });
        } else if (requestCode == REQ_IMPORT_SAVES) {
            pushFilesStatusToNative("Restoring saves...", SnakesNative.FILES_TONE_NORMAL, false);
            ioExec.execute(() -> {
                GameDataManager.ImportResult res = GameDataManager.importSavesZip(SnakesGameActivity.this, uri);
                runOnUiThread(() -> {
                    fileIoBusy = false;
                    if (res.ok) {
                        String msg = "Restored " + res.importedCount + (res.importedCount == 1 ? " save!" : " saves!");
                        pushFilesStatusToNative(msg, SnakesNative.FILES_TONE_OK, true);
                    } else {
                        pushFilesStatusToNative("No saves found in ZIP", SnakesNative.FILES_TONE_ERROR, false);
                    }
                });
            });
        } else if (requestCode == REQ_IMPORT_PKG || requestCode == REQ_IMPORT_FOLDER) {
            pushFilesStatusToNative("Importing files...", SnakesNative.FILES_TONE_NORMAL, false);
            final boolean isFolder = (requestCode == REQ_IMPORT_FOLDER);
            ioExec.execute(() -> {
                GameDataManager.ImportResult res = isFolder
                        ? GameDataManager.importFolder(SnakesGameActivity.this, uri)
                        : GameDataManager.importPackage(SnakesGameActivity.this, uri);
                runOnUiThread(() -> {
                    fileIoBusy = false;
                    if (res.ok) {
                        pushFilesStatusToNative("Reloading Snakes...", SnakesNative.FILES_TONE_OK, false);
                        relaunchViaLauncher(true);
                    } else {
                        pushFilesStatusToNative("Invalid Snakes files", SnakesNative.FILES_TONE_ERROR, false);
                    }
                });
            });
        }
    }

    private void relaunchViaLauncher(boolean autoRelaunchGame) {
        stopNativePolling();
        if (!mBrokenLibraries) {
            try {
                SnakesNative.nativeRequestQuit();
            } catch (UnsatisfiedLinkError ignored) {
            }
        }
        Intent intent = new Intent(this, LauncherActivity.class);
        intent.putExtra(LauncherActivity.EXTRA_RELAUNCH_GAME, autoRelaunchGame);
        intent.addFlags(Intent.FLAG_ACTIVITY_NEW_TASK | Intent.FLAG_ACTIVITY_CLEAR_TOP | Intent.FLAG_ACTIVITY_SINGLE_TOP);
        startActivity(intent);
        finish();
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
        pushTouchConfigToNative();
        if (mLayout != null) {
            mLayout.requestApplyInsets();
        }
        if (touchOverlay != null) {
            touchOverlay.forceResyncLayout();
        }
        syncAudioFocus();
        startNativePolling();
    }

    @Override
    protected void onPause() {
        activityResumed = false;
        abandonAudioFocus();
        stopNativePolling();
        if (touchOverlay != null) {
            touchOverlay.releaseAllTrackedKeys();
        }
        super.onPause();
    }

    @Override
    protected void onDestroy() {
        activityResumed = false;
        abandonAudioFocus();
        stopNativePolling();
        ioExec.shutdownNow();
        if (!mBrokenLibraries) {
            try {
                SnakesNative.nativeSetSettingsPaused(false);
            } catch (UnsatisfiedLinkError ignored) {
            }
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
        if (!mBrokenLibraries) {
            try {
                SnakesNative.nativeRequestOpenOptions();
            } catch (UnsatisfiedLinkError ignored) {
            }
        }
    }
}
