package com.snakesdecomp.android;

import android.app.AlertDialog;
import android.content.ActivityNotFoundException;
import android.content.ClipData;
import android.content.Context;
import android.content.Intent;
import android.content.pm.PackageManager;
import android.content.pm.ResolveInfo;
import android.content.res.Configuration;
import android.graphics.Color;
import android.graphics.Typeface;
import android.graphics.drawable.GradientDrawable;
import android.hardware.input.InputManager;
import android.media.AudioAttributes;
import android.media.AudioFocusRequest;
import android.media.AudioManager;
import android.net.Uri;
import android.net.wifi.WifiManager;
import android.os.Build;
import android.os.Bundle;
import android.os.VibrationEffect;
import android.os.Vibrator;
import android.os.VibratorManager;
import android.text.InputFilter;
import android.text.InputType;
import android.view.Choreographer;
import android.view.InputDevice;
import android.view.KeyEvent;
import android.view.View;
import android.view.WindowInsets;
import android.view.WindowInsetsController;
import android.view.WindowManager;
import android.widget.Button;
import android.widget.EditText;
import android.widget.LinearLayout;
import android.widget.TextView;

import androidx.core.content.FileProvider;

import org.libsdl.app.SDLActivity;

import java.io.File;
import java.util.List;
import java.util.Locale;
import java.util.concurrent.ExecutorService;
import java.util.concurrent.Executors;

/**
 * Native SDL3 gameplay activity running in an isolated ":game" process so relaunching
 * always starts with clean C runtime state.
 * Full edge-to-edge Portrait & Landscape gameplay with 100% native in-game C/OpenGL
 * multi-touch controls, Bluetooth/USB gamepads, gameplay & UI haptics, Android Audio Focus,
 * bidirectional sync with the in-game Options menu, and in-game SAF Game Files & Save Backups.
 */
public final class SnakesGameActivity extends SDLActivity
        implements InputManager.InputDeviceListener {

    private static final int REQ_EXPORT_SAVES  = 4101;
    private static final int REQ_IMPORT_SAVES  = 4102;
    private static final int REQ_IMPORT_PKG    = 4103;
    private static final int REQ_IMPORT_FOLDER = 4104;

    private final ExecutorService ioExec = Executors.newSingleThreadExecutor();
    private GamePrefs prefs;
    private InputManager inputManager;
    private AudioManager audioManager;
    private AudioFocusRequest audioFocusRequest;
    private Vibrator vibrator;
    private WifiManager.MulticastLock multicastLock;
    private WifiManager.WifiLock wifiLock;
    private boolean hasPhysicalGamepad = false;
    private boolean nativePollActive = false;
    private boolean hasAudioFocus = false;
    private boolean activityResumed = false;
    private volatile boolean fileIoBusy = false;
    private String lastNativeLangCode = "";

    private Context localizedContext() {
        String code = null;
        if (!mBrokenLibraries) {
            try {
                code = SnakesNative.nativeGetLangCode();
            } catch (UnsatisfiedLinkError ignored) {
            }
        }
        if (code == null || code.isEmpty()) return this;
        Configuration cfg = new Configuration(getResources().getConfiguration());
        cfg.setLocale(new Locale(code));
        return createConfigurationContext(cfg);
    }

    private String locStr(int resId) {
        return localizedContext().getString(resId);
    }

    private String locStr(int resId, Object... args) {
        return localizedContext().getString(resId, args);
    }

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
                        syncAudioFocus();
                    }

                    int fileAct = SnakesNative.nativePollFileActionRequest();
                    if (fileAct != SnakesNative.FILE_ACT_NONE) {
                        handleNativeFileAction(fileAct);
                        if (!nativePollActive) return;
                    }

                    String curLang = SnakesNative.nativeGetLangCode();
                    if (curLang != null && !curLang.isEmpty() && !curLang.equals(lastNativeLangCode)) {
                        lastNativeLangCode = curLang;
                        if (!fileIoBusy) {
                            pushFilesStatusToNative(
                                    GameDataManager.getCompactStatusLine(localizedContext()),
                                    SnakesNative.FILES_TONE_NORMAL, false);
                        }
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
        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.R) {
            WindowManager.LayoutParams lp = getWindow().getAttributes();
            lp.layoutInDisplayCutoutMode = WindowManager.LayoutParams.LAYOUT_IN_DISPLAY_CUTOUT_MODE_ALWAYS;
            getWindow().setAttributes(lp);
        } else if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.P) {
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
        pushMultiplayerConfigToNative();
        pushFullScreenViewportToNative();
        pushFilesStatusToNative(GameDataManager.getCompactStatusLine(localizedContext()), SnakesNative.FILES_TONE_NORMAL, false);

        View insetTarget = (mLayout != null) ? mLayout : getWindow().getDecorView();
        if (insetTarget != null) {
            insetTarget.setOnApplyWindowInsetsListener((v, insets) -> {
                updateSafeInsets(insets);
                return insets;
            });
            insetTarget.requestApplyInsets();
        }

        inputManager = (InputManager) getSystemService(INPUT_SERVICE);
        if (inputManager != null) {
            inputManager.registerInputDeviceListener(this, null);
        }
        refreshGamepadPresence();
    }

    private void pushTouchConfigToNative() {
        if (mBrokenLibraries || prefs == null) return;
        try {
            prefs.pushTouchToNative();
        } catch (UnsatisfiedLinkError ignored) {
        }
    }

    private void pushMultiplayerConfigToNative() {
        if (mBrokenLibraries || prefs == null) return;
        try {
            prefs.pushMultiplayerToNative();
        } catch (UnsatisfiedLinkError ignored) {
        }
    }

    private void acquireMulticastLock() {
        try {
            if (multicastLock == null) {
                WifiManager wifi = (WifiManager) getApplicationContext().getSystemService(Context.WIFI_SERVICE);
                if (wifi != null) {
                    multicastLock = wifi.createMulticastLock("SnakesLanDiscovery");
                    multicastLock.setReferenceCounted(false);
                }
            }
            if (multicastLock != null && !multicastLock.isHeld()) {
                multicastLock.acquire();
            }
        } catch (SecurityException ignored) {
        }
    }

    private void releaseMulticastLock() {
        try {
            if (multicastLock != null && multicastLock.isHeld()) {
                multicastLock.release();
            }
        } catch (Exception ignored) {
        }
    }

    private void acquireWifiLock() {
        try {
            if (wifiLock == null) {
                WifiManager wifi = (WifiManager) getApplicationContext().getSystemService(Context.WIFI_SERVICE);
                if (wifi != null) {
                    int mode;
                    if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.Q) {
                        mode = WifiManager.WIFI_MODE_FULL_LOW_LATENCY;
                    } else {
                        @SuppressWarnings("deprecation")
                        int legacyMode = WifiManager.WIFI_MODE_FULL_HIGH_PERF;
                        mode = legacyMode;
                    }
                    wifiLock = wifi.createWifiLock(mode, "SnakesLanLowLatency");
                    wifiLock.setReferenceCounted(false);
                }
            }
            if (wifiLock != null && !wifiLock.isHeld()) {
                wifiLock.acquire();
            }
        } catch (SecurityException ignored) {
        }
    }

    private void releaseWifiLock() {
        try {
            if (wifiLock != null && wifiLock.isHeld()) {
                wifiLock.release();
            }
        } catch (Exception ignored) {
        }
    }

    private void pushFullScreenViewportToNative() {
        if (mBrokenLibraries) return;
        try {
            SnakesNative.nativeSetViewportRect(0, 0, 0, 0);
            float density = getResources().getDisplayMetrics().density;
            SnakesNative.nativeSetSafeInsets(0, 0, 0, 0, density);
        } catch (UnsatisfiedLinkError ignored) {
        }
    }

    private void releaseAllNativeKeys() {
        if (mBrokenLibraries) return;
        try {
            SnakesNative.nativeReleaseAllKeys();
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

    private void pushSendGameStatusToNative(int state, int progressPct, String status) {
        if (mBrokenLibraries || status == null) return;
        try {
            SnakesNative.nativeSetSendGameStatus(state, progressPct, status);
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
            case SnakesNative.HAPTIC_UI_TAP:
                ms = 8L; amp = 55;
                break;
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
        releaseAllNativeKeys();
        try {
            switch (act) {
                case SnakesNative.FILE_ACT_EXPORT_SAVES: {
                    if (!GameDataManager.hasSaveFiles(this)) {
                        pushFilesStatusToNative(locStr(R.string.files_no_saves_yet), SnakesNative.FILES_TONE_ERROR, false);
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
                    pushFilesStatusToNative(locStr(R.string.files_removing), SnakesNative.FILES_TONE_NORMAL, false);
                    ioExec.execute(() -> {
                        GameDataManager.clearGameData(SnakesGameActivity.this);
                        runOnUiThread(() -> {
                            fileIoBusy = false;
                            relaunchViaLauncher(false, true);
                        });
                    });
                    break;
                }
                case SnakesNative.FILE_ACT_SEND_GAME: {
                    startSendGameFlow();
                    break;
                }
                case SnakesNative.FILE_ACT_EDIT_MP_NAME: {
                    showSnakesInputDialog(
                            locStr(R.string.dialog_mp_name_title),
                            locStr(R.string.dialog_mp_name_sub),
                            prefs != null ? prefs.mpPlayerName : "Snakes",
                            locStr(R.string.dialog_mp_name_hint),
                            16,
                            false,
                            val -> {
                                if (prefs == null) return;
                                prefs.mpPlayerName = GamePrefs.sanitizePlayerName(val);
                                prefs.save(SnakesGameActivity.this);
                                pushMultiplayerConfigToNative();
                            });
                    break;
                }
                case SnakesNative.FILE_ACT_EDIT_MP_IP: {
                    showSnakesInputDialog(
                            locStr(R.string.dialog_mp_ip_title),
                            locStr(R.string.dialog_mp_ip_sub),
                            prefs != null ? prefs.mpDirectIp : "",
                            locStr(R.string.dialog_mp_ip_hint),
                            48,
                            true,
                            val -> {
                                if (prefs == null) return;
                                prefs.mpDirectIp = (val != null) ? val.trim() : "";
                                prefs.save(SnakesGameActivity.this);
                                pushMultiplayerConfigToNative();
                            });
                    break;
                }
                default:
                    break;
            }
        } catch (ActivityNotFoundException e) {
            pushFilesStatusToNative(locStr(R.string.files_no_picker), SnakesNative.FILES_TONE_ERROR, false);
        }
    }

    private interface TextSubmitCallback {
        void onSubmit(String value);
    }

    private void showSnakesInputDialog(
            String title, String subtitle, String initialValue, String hint,
            int maxLen, boolean allowClearAuto, TextSubmitCallback onSubmit) {
        final float d = getResources().getDisplayMetrics().density;
        final int pad = Math.round(18f * d);

        LinearLayout root = new LinearLayout(this);
        root.setOrientation(LinearLayout.VERTICAL);
        root.setPadding(pad, Math.round(16f * d), pad, Math.round(12f * d));
        GradientDrawable bg = new GradientDrawable();
        bg.setColor(0xFF110066);
        bg.setStroke(Math.max(2, Math.round(1.5f * d)), 0xFFAAAAFF);
        bg.setCornerRadius(Math.round(8f * d));
        root.setBackground(bg);

        TextView tvTitle = new TextView(this);
        tvTitle.setText(title);
        tvTitle.setTextColor(0xFFAAAAFF);
        tvTitle.setTextSize(17f);
        tvTitle.setTypeface(Typeface.DEFAULT_BOLD);
        root.addView(tvTitle);

        TextView tvSub = new TextView(this);
        tvSub.setText(subtitle);
        tvSub.setTextColor(0xFF8899CC);
        tvSub.setTextSize(12.5f);
        tvSub.setPadding(0, Math.round(4f * d), 0, Math.round(12f * d));
        root.addView(tvSub);

        final EditText input = new EditText(this);
        input.setSingleLine(true);
        input.setFilters(new InputFilter[] { new InputFilter.LengthFilter(maxLen) });
        input.setInputType(allowClearAuto
                ? (InputType.TYPE_CLASS_TEXT | InputType.TYPE_TEXT_VARIATION_URI)
                : (InputType.TYPE_CLASS_TEXT | InputType.TYPE_TEXT_FLAG_NO_SUGGESTIONS));
        input.setHint(hint);
        input.setHintTextColor(0xFF666699);
        input.setTextColor(Color.WHITE);
        input.setTextSize(15f);
        input.setPadding(Math.round(12f * d), Math.round(10f * d), Math.round(12f * d), Math.round(10f * d));
        GradientDrawable editBg = new GradientDrawable();
        editBg.setColor(0xFF080033);
        editBg.setStroke(Math.max(1, Math.round(1.2f * d)), 0xFF666699);
        editBg.setCornerRadius(Math.round(6f * d));
        input.setBackground(editBg);
        if (initialValue != null) {
            input.setText(initialValue);
            input.setSelection(initialValue.length());
        }
        root.addView(input);

        AlertDialog.Builder builder = new AlertDialog.Builder(this, android.R.style.Theme_DeviceDefault_Dialog_Alert);
        builder.setView(root);
        builder.setPositiveButton(locStr(R.string.dialog_btn_save), (dlg, which) -> onSubmit.onSubmit(input.getText().toString()));
        builder.setNegativeButton(locStr(R.string.dialog_btn_cancel), null);
        if (allowClearAuto) {
            builder.setNeutralButton(locStr(R.string.dialog_btn_auto_lan), (dlg, which) -> onSubmit.onSubmit(""));
        }

        AlertDialog dlg = builder.create();
        dlg.setOnDismissListener(d2 -> applyImmersiveMode());
        dlg.show();

        if (dlg.getWindow() != null) {
            dlg.getWindow().setBackgroundDrawable(bg);
            dlg.getWindow().setSoftInputMode(WindowManager.LayoutParams.SOFT_INPUT_STATE_ALWAYS_VISIBLE);
        }
        int[] btnIds = { AlertDialog.BUTTON_POSITIVE, AlertDialog.BUTTON_NEGATIVE, AlertDialog.BUTTON_NEUTRAL };
        for (int bid : btnIds) {
            Button b = dlg.getButton(bid);
            if (b != null) {
                b.setTextColor(bid == AlertDialog.BUTTON_POSITIVE ? 0xFF00EE55 : 0xFFAAAAFF);
                b.setTypeface(Typeface.DEFAULT_BOLD);
            }
        }
        input.requestFocus();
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
            pushFilesStatusToNative(GameDataManager.getCompactStatusLine(localizedContext()), SnakesNative.FILES_TONE_NORMAL, false);
            return;
        }
        final Uri uri = data.getData();
        final Context lctx = localizedContext();
        fileIoBusy = true;

        if (requestCode == REQ_EXPORT_SAVES) {
            pushFilesStatusToNative(lctx.getString(R.string.files_exporting_saves), SnakesNative.FILES_TONE_NORMAL, false);
            ioExec.execute(() -> {
                GameDataManager.ImportResult res = GameDataManager.exportSavesZip(lctx, uri);
                runOnUiThread(() -> {
                    fileIoBusy = false;
                    if (res.ok) {
                        String msg = (res.importedCount == 1)
                                ? lctx.getString(R.string.files_exported_one)
                                : lctx.getString(R.string.files_exported_many, res.importedCount);
                        pushFilesStatusToNative(msg, SnakesNative.FILES_TONE_OK, false);
                    } else {
                        pushFilesStatusToNative(lctx.getString(R.string.files_export_failed), SnakesNative.FILES_TONE_ERROR, false);
                    }
                });
            });
        } else if (requestCode == REQ_IMPORT_SAVES) {
            pushFilesStatusToNative(lctx.getString(R.string.files_restoring_saves), SnakesNative.FILES_TONE_NORMAL, false);
            ioExec.execute(() -> {
                GameDataManager.ImportResult res = GameDataManager.importSavesZip(lctx, uri);
                runOnUiThread(() -> {
                    fileIoBusy = false;
                    if (res.ok) {
                        String msg = (res.importedCount == 1)
                                ? lctx.getString(R.string.files_restored_one)
                                : lctx.getString(R.string.files_restored_many, res.importedCount);
                        pushFilesStatusToNative(msg, SnakesNative.FILES_TONE_OK, true);
                    } else {
                        pushFilesStatusToNative(lctx.getString(R.string.files_no_saves_in_zip), SnakesNative.FILES_TONE_ERROR, false);
                    }
                });
            });
        } else if (requestCode == REQ_IMPORT_PKG || requestCode == REQ_IMPORT_FOLDER) {
            pushFilesStatusToNative(lctx.getString(R.string.files_importing), SnakesNative.FILES_TONE_NORMAL, false);
            final boolean isFolder = (requestCode == REQ_IMPORT_FOLDER);
            ioExec.execute(() -> {
                GameDataManager.ImportResult res = isFolder
                        ? GameDataManager.importFolder(lctx, uri)
                        : GameDataManager.importPackage(lctx, uri);
                runOnUiThread(() -> {
                    fileIoBusy = false;
                    if (res.ok) {
                        pushFilesStatusToNative(lctx.getString(R.string.files_reloading), SnakesNative.FILES_TONE_OK, false);
                        relaunchViaLauncher(true, false);
                    } else {
                        pushFilesStatusToNative(lctx.getString(R.string.files_invalid), SnakesNative.FILES_TONE_ERROR, false);
                    }
                });
            });
        }
    }

    private void startSendGameFlow() {
        fileIoBusy = true;
        final Context lctx = localizedContext();
        pushSendGameStatusToNative(SnakesNative.SEND_STATE_WORKING, 5, lctx.getString(R.string.send_checking));
        ioExec.execute(() -> {
            ApkBundler.BundleResult res = ApkBundler.buildStandaloneApk(
                    lctx,
                    (pct, status) -> runOnUiThread(() ->
                            pushSendGameStatusToNative(SnakesNative.SEND_STATE_WORKING, pct, status)));
            runOnUiThread(() -> {
                fileIoBusy = false;
                if (isFinishing() || isDestroyed()) return;
                if (res.ok && res.apkFile != null) {
                    pushSendGameStatusToNative(SnakesNative.SEND_STATE_READY, 100, res.message);
                    launchApkShareSheet(res.apkFile);
                } else {
                    String err = (res.message != null && !res.message.isEmpty())
                            ? res.message : lctx.getString(R.string.send_failed_build);
                    pushSendGameStatusToNative(SnakesNative.SEND_STATE_ERROR, 0, err);
                }
            });
        });
    }

    private void launchApkShareSheet(File apkFile) {
        try {
            Uri uri = FileProvider.getUriForFile(
                    this,
                    getPackageName() + ".fileprovider",
                    apkFile);

            Intent send = new Intent(Intent.ACTION_SEND);
            send.setType("application/vnd.android.package-archive");
            send.putExtra(Intent.EXTRA_STREAM, uri);
            send.putExtra(Intent.EXTRA_SUBJECT, "Snakes HD");
            send.putExtra(Intent.EXTRA_TITLE, apkFile.getName());
            send.addFlags(Intent.FLAG_GRANT_READ_URI_PERMISSION);
            send.setClipData(ClipData.newUri(getContentResolver(), apkFile.getName(), uri));

            // Extra grant for Android 7-9 share targets alongside ClipData for Android 10+
            try {
                List<ResolveInfo> targets = getPackageManager()
                        .queryIntentActivities(send, PackageManager.MATCH_DEFAULT_ONLY);
                for (ResolveInfo ri : targets) {
                    if (ri.activityInfo != null && ri.activityInfo.packageName != null) {
                        grantUriPermission(ri.activityInfo.packageName, uri,
                                Intent.FLAG_GRANT_READ_URI_PERMISSION);
                    }
                }
            } catch (Exception ignored) {
            }

            Intent chooser = Intent.createChooser(send, locStr(R.string.send_chooser_title));
            chooser.addFlags(Intent.FLAG_GRANT_READ_URI_PERMISSION);
            startActivity(chooser);
        } catch (Exception e) {
            pushSendGameStatusToNative(SnakesNative.SEND_STATE_ERROR, 0, locStr(R.string.send_share_unavailable));
        }
    }

    private void relaunchViaLauncher(boolean autoRelaunchGame, boolean skipBundledExtract) {
        stopNativePolling();
        if (!mBrokenLibraries) {
            try {
                SnakesNative.nativeRequestQuit();
            } catch (UnsatisfiedLinkError ignored) {
            }
        }
        Intent intent = new Intent(this, LauncherActivity.class);
        intent.putExtra(LauncherActivity.EXTRA_RELAUNCH_GAME, autoRelaunchGame);
        intent.putExtra(LauncherActivity.EXTRA_SKIP_BUNDLED_EXTRACT, skipBundledExtract);
        intent.addFlags(Intent.FLAG_ACTIVITY_NEW_TASK | Intent.FLAG_ACTIVITY_CLEAR_TOP | Intent.FLAG_ACTIVITY_SINGLE_TOP);
        startActivity(intent);
        finish();
    }

    private void updateSafeInsets(WindowInsets insets) {
        if (mBrokenLibraries || insets == null) return;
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
        try {
            float density = getResources().getDisplayMetrics().density;
            SnakesNative.nativeSetSafeInsets(left, top, right, bottom, density);
        } catch (UnsatisfiedLinkError ignored) {
        }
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
        } else {
            releaseAllNativeKeys();
        }
    }

    @Override
    public void onConfigurationChanged(Configuration newConfig) {
        super.onConfigurationChanged(newConfig);
        applyImmersiveMode();
        View insetTarget = (mLayout != null) ? mLayout : getWindow().getDecorView();
        if (insetTarget != null) {
            insetTarget.requestApplyInsets();
        }
    }

    @Override
    protected void onResume() {
        super.onResume();
        activityResumed = true;
        applyImmersiveMode();
        acquireMulticastLock();
        acquireWifiLock();
        pushTouchConfigToNative();
        pushMultiplayerConfigToNative();
        refreshGamepadPresence();
        View insetTarget = (mLayout != null) ? mLayout : getWindow().getDecorView();
        if (insetTarget != null) {
            insetTarget.requestApplyInsets();
        }
        syncAudioFocus();
        startNativePolling();
    }

    @Override
    protected void onPause() {
        activityResumed = false;
        releaseWifiLock();
        releaseMulticastLock();
        abandonAudioFocus();
        stopNativePolling();
        releaseAllNativeKeys();
        super.onPause();
    }

    @Override
    protected void onDestroy() {
        activityResumed = false;
        releaseWifiLock();
        releaseMulticastLock();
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
        if (!mBrokenLibraries) {
            try {
                SnakesNative.nativeSetJavaGamepadPresent(hasPhysicalGamepad);
            } catch (UnsatisfiedLinkError ignored) {
            }
        }
    }

    @Override
    public void onInputDeviceAdded(int deviceId) {
        refreshGamepadPresence();
    }

    @Override
    public void onInputDeviceRemoved(int deviceId) {
        refreshGamepadPresence();
    }

    @Override
    public void onInputDeviceChanged(int deviceId) {
        refreshGamepadPresence();
    }
}
