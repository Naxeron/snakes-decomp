package com.snakesdecomp.android;

import android.content.Context;
import android.os.Build;

import java.io.File;
import java.io.FileInputStream;
import java.io.FileOutputStream;
import java.io.IOException;
import java.util.ArrayList;
import java.util.List;
import java.util.Properties;

/**
 * Cross-process persistent settings stored in app-private files/snakes_prefs.properties
 * so LauncherActivity (main process) and SnakesGameActivity (:game process) stay in sync.
 */
public final class GamePrefs {
    public static final String TOUCH_AUTO   = "auto";
    public static final String TOUCH_ALWAYS = "always";
    public static final String TOUCH_HIDDEN = "hidden";

    public static final String LAYOUT_DPAD  = "dpad";
    public static final String LAYOUT_SPLIT = "split";
    public static final String LAYOUT_SWIPE = "swipe";

    public static final int STEER_RELATIVE    = 0;
    public static final int STEER_4WAY_FIXED  = 1;
    public static final int STEER_4WAY_CHASE  = 2;

    public static final int SPRITES_PIXEL   = 0;
    public static final int SPRITES_SMOOTH  = 1;
    public static final int SPRITES_XBRZ    = 2;
    public static final int SPRITES_6XBRZ   = 3;
    public static final int SPRITES_BICUBIC = 4;
    public static final int SPRITES_JINC    = 5;
    public static final int SPRITES_MMPX    = 6;
    public static final int SPRITES_MAX     = SPRITES_MMPX;

    public boolean hdRenderer    = true;
    public boolean widescreen    = true;
    public boolean hqAudio       = true;
    public boolean audioReverb   = true;
    public int     audioVolume   = 100;   // 0..100% (0 = muted, releases Android audio focus)
    public boolean hdFont        = true;
    public boolean highFps       = true;
    public boolean hdFog         = true;
    public boolean hdShaders     = true;
    public boolean hdBloom       = true;
    public int     msaaSamples   = 4;     // 0, 2, or 4
    public boolean showFps       = false;
    public int     hdSprites     = SPRITES_XBRZ;
    public boolean skipIntro     = false;

    public String  touchMode     = TOUCH_AUTO;
    public int     touchOpacity  = 72;    // 30..100% (used for translucent landscape controls)
    public boolean touchMirror   = false; // Left-handed / mirrored deck
    public int     touchScale    = 100;   // 80..125% control size multiplier
    public boolean haptics       = true;

    private static final int PREFS_VERSION = 2;

    // Experimental Controls Lab settings (default to Crisp preset so improvements are immediate)
    public boolean ctrlTapLatch     = true;
    public boolean ctrlTurnQueue    = true;
    public int     ctrlCornerGrace  = 0;   // 0=Off (turns strictly on lit tile), 1..2=experimental rewind
    public int     ctrlSteerMode    = STEER_RELATIVE;
    public int     ctrlTurnSnap     = 65;  // 0..100%
    public int     ctrlCamStiffness = 75;  // 35..100%
    public boolean ctrlLowLatency   = true;

    public String  touchLayout      = LAYOUT_DPAD;
    public boolean smartDpad        = true;
    public boolean extraButtons     = true;

    // Local Wi-Fi / LAN Multiplayer settings
    public String  mpPlayerName     = defaultDeviceName();
    public String  mpDirectIp       = "";
    public int     mpPort           = 26450;

    public static String sanitizePlayerName(String raw) {
        if (raw == null) return "Snakes";
        StringBuilder sb = new StringBuilder();
        for (int i = 0; i < raw.length() && sb.length() < 16; i++) {
            char c = raw.charAt(i);
            if (c >= 32 && c < 127) sb.append(c);
        }
        String trimmed = sb.toString().trim();
        return trimmed.isEmpty() ? "Snakes" : trimmed;
    }

    private static String defaultDeviceName() {
        return sanitizePlayerName(Build.MODEL);
    }

    public void applyVisualPresetVanilla() {
        hdRenderer  = false;
        widescreen  = false;
        highFps     = false;
        hdFog       = false;
        hdShaders   = false;
        hdBloom     = false;
        msaaSamples = 0;
        hdFont      = false;
        hdSprites   = SPRITES_PIXEL;
    }

    public void applyVisualPresetUpgraded() {
        hdRenderer  = true;
        widescreen  = true;
        highFps     = true;
        hdFog       = true;
        hdShaders   = true;
        hdBloom     = true;
        msaaSamples = 4;
        hdFont      = true;
        hdSprites   = SPRITES_XBRZ;
    }

    public String currentVisualPresetName() {
        if (!hdRenderer && !widescreen && !highFps && !hdFog && !hdShaders
                && !hdBloom && sanitizeMsaa(msaaSamples) == 0 && !hdFont
                && hdSprites == SPRITES_PIXEL) {
            return "vanilla";
        }
        if (hdRenderer && widescreen && highFps && hdFog && hdShaders
                && hdBloom && sanitizeMsaa(msaaSamples) == 4 && hdFont
                && hdSprites == SPRITES_XBRZ) {
            return "upgraded";
        }
        return "custom";
    }

    public void applyPresetOriginal() {
        ctrlTapLatch     = false;
        ctrlTurnQueue    = false;
        ctrlCornerGrace  = 0;
        ctrlSteerMode    = STEER_RELATIVE;
        ctrlTurnSnap     = 0;
        ctrlCamStiffness = 35;
        ctrlLowLatency   = false;
        smartDpad        = false;
    }

    public void applyPresetCrisp() {
        ctrlTapLatch     = true;
        ctrlTurnQueue    = true;
        ctrlCornerGrace  = 0;
        ctrlSteerMode    = STEER_RELATIVE;
        ctrlTurnSnap     = 65;
        ctrlCamStiffness = 75;
        ctrlLowLatency   = true;
        smartDpad        = true;
    }

    public void applyPresetArcade() {
        ctrlTapLatch     = true;
        ctrlTurnQueue    = true;
        ctrlCornerGrace  = 0;
        ctrlSteerMode    = STEER_4WAY_FIXED;
        ctrlTurnSnap     = 100;
        ctrlCamStiffness = 95;
        ctrlLowLatency   = true;
        smartDpad        = true;
    }

    public String currentPresetName() {
        if (!ctrlTapLatch && !ctrlTurnQueue && ctrlCornerGrace == 0
                && ctrlSteerMode == STEER_RELATIVE && ctrlTurnSnap == 0
                && ctrlCamStiffness == 35 && !ctrlLowLatency && !smartDpad) {
            return "original";
        }
        if (ctrlTapLatch && ctrlTurnQueue && ctrlCornerGrace == 0
                && ctrlSteerMode == STEER_RELATIVE && ctrlTurnSnap == 65
                && ctrlCamStiffness == 75 && ctrlLowLatency && smartDpad) {
            return "crisp";
        }
        if (ctrlTapLatch && ctrlTurnQueue && ctrlCornerGrace == 0
                && ctrlSteerMode == STEER_4WAY_FIXED && ctrlTurnSnap == 100
                && ctrlCamStiffness == 95 && ctrlLowLatency && smartDpad) {
            return "arcade";
        }
        return "custom";
    }

    public static int sanitizeMsaa(int v) {
        if (v <= 0) return 0;
        if (v <= 2) return 2;
        return 4;
    }

    private static int parseIntClamped(Properties props, String key, int def, int min, int max) {
        int val = def;
        try {
            val = Integer.parseInt(props.getProperty(key, Integer.toString(def)));
        } catch (NumberFormatException ignored) {
            val = def;
        }
        return Math.max(min, Math.min(max, val));
    }

    private static File prefsFile(Context ctx) {
        return new File(ctx.getFilesDir(), "snakes_prefs.properties");
    }

    public static GamePrefs load(Context ctx) {
        GamePrefs p = new GamePrefs();
        File f = prefsFile(ctx);
        if (!f.isFile()) return p;
        Properties props = new Properties();
        boolean needsMigrationSave = false;
        try (FileInputStream fis = new FileInputStream(f)) {
            props.load(fis);
            int prefsVersion = parseIntClamped(props, "prefsVersion", 1, 1, 999);

            p.hdRenderer    = Boolean.parseBoolean(props.getProperty("hdRenderer", "true"));
            p.widescreen    = Boolean.parseBoolean(props.getProperty("widescreen", "true"));
            p.hqAudio       = Boolean.parseBoolean(props.getProperty("hqAudio", "true"));
            p.audioReverb   = Boolean.parseBoolean(props.getProperty("audioReverb", "true"));
            p.audioVolume   = parseIntClamped(props, "audioVolume", 100, 0, 100);
            p.hdFont        = Boolean.parseBoolean(props.getProperty("hdFont", "true"));
            p.highFps       = Boolean.parseBoolean(props.getProperty("highFps", "true"));
            p.hdFog         = Boolean.parseBoolean(props.getProperty("hdFog", "true"));
            p.hdShaders     = Boolean.parseBoolean(props.getProperty("hdShaders", "true"));
            p.hdBloom       = Boolean.parseBoolean(props.getProperty("hdBloom", "true"));
            p.msaaSamples   = sanitizeMsaa(parseIntClamped(props, "msaaSamples", 4, 0, 4));
            p.showFps       = Boolean.parseBoolean(props.getProperty("showFps", "false"));
            if (props.containsKey("hdSprites")) {
                p.hdSprites = parseIntClamped(props, "hdSprites", SPRITES_XBRZ, SPRITES_PIXEL, SPRITES_MAX);
            } else {
                p.hdSprites = SPRITES_XBRZ;
            }
            p.skipIntro     = Boolean.parseBoolean(props.getProperty("skipIntro", "false"));
            p.touchMode     = props.getProperty("touchMode", TOUCH_AUTO);
            if (!TOUCH_AUTO.equals(p.touchMode) && !TOUCH_ALWAYS.equals(p.touchMode) && !TOUCH_HIDDEN.equals(p.touchMode)) {
                p.touchMode = TOUCH_AUTO;
            }
            p.touchOpacity  = parseIntClamped(props, "touchOpacity", 72, 30, 100);
            p.touchMirror   = Boolean.parseBoolean(props.getProperty("touchMirror", "false"));
            p.touchScale    = parseIntClamped(props, "touchScale", 100, 80, 125);
            p.haptics       = Boolean.parseBoolean(props.getProperty("haptics", "true"));

            p.ctrlTapLatch     = Boolean.parseBoolean(props.getProperty("ctrlTapLatch", "true"));
            p.ctrlTurnQueue    = Boolean.parseBoolean(props.getProperty("ctrlTurnQueue", "true"));
            p.ctrlCornerGrace  = parseIntClamped(props, "ctrlCornerGrace", 0, 0, 2);
            p.ctrlSteerMode    = parseIntClamped(props, "ctrlSteerMode", STEER_RELATIVE, 0, 2);
            p.ctrlTurnSnap     = parseIntClamped(props, "ctrlTurnSnap", 65, 0, 100);
            p.ctrlCamStiffness = parseIntClamped(props, "ctrlCamStiffness", 75, 35, 100);
            p.ctrlLowLatency   = Boolean.parseBoolean(props.getProperty("ctrlLowLatency", "true"));

            // Migrate v1 installs away from legacy ctrlCornerGrace=1/2 default that rewound turns onto previous tile
            if (prefsVersion < PREFS_VERSION) {
                p.ctrlCornerGrace = 0;
                needsMigrationSave = true;
            }

            p.touchLayout = props.getProperty("touchLayout", LAYOUT_DPAD);
            if (!LAYOUT_DPAD.equals(p.touchLayout) && !LAYOUT_SPLIT.equals(p.touchLayout) && !LAYOUT_SWIPE.equals(p.touchLayout)) {
                p.touchLayout = LAYOUT_DPAD;
            }
            p.smartDpad    = Boolean.parseBoolean(props.getProperty("smartDpad", "true"));
            p.extraButtons = Boolean.parseBoolean(props.getProperty("extraButtons", "true"));
            p.mpPlayerName = sanitizePlayerName(props.getProperty("mpPlayerName", defaultDeviceName()));
            p.mpDirectIp   = props.getProperty("mpDirectIp", "").trim();
            p.mpPort       = parseIntClamped(props, "mpPort", 26450, 1024, 65535);
        } catch (IOException ignored) {
        }
        if (needsMigrationSave) {
            p.save(ctx);
        }
        return p;
    }

    public void save(Context ctx) {
        Properties props = new Properties();
        props.setProperty("prefsVersion", Integer.toString(PREFS_VERSION));
        props.setProperty("hdRenderer", Boolean.toString(hdRenderer));
        props.setProperty("widescreen", Boolean.toString(widescreen));
        props.setProperty("hqAudio", Boolean.toString(hqAudio));
        props.setProperty("audioReverb", Boolean.toString(audioReverb));
        props.setProperty("audioVolume", Integer.toString(Math.max(0, Math.min(100, audioVolume))));
        props.setProperty("hdFont", Boolean.toString(hdFont));
        props.setProperty("highFps", Boolean.toString(highFps));
        props.setProperty("hdFog", Boolean.toString(hdFog));
        props.setProperty("hdShaders", Boolean.toString(hdShaders));
        props.setProperty("hdBloom", Boolean.toString(hdBloom));
        props.setProperty("msaaSamples", Integer.toString(sanitizeMsaa(msaaSamples)));
        props.setProperty("showFps", Boolean.toString(showFps));
        int spr = Math.max(SPRITES_PIXEL, Math.min(SPRITES_MAX, hdSprites));
        props.setProperty("hdSprites", Integer.toString(spr));
        props.setProperty("smoothSprites", Boolean.toString(spr > SPRITES_PIXEL));
        props.setProperty("skipIntro", Boolean.toString(skipIntro));
        props.setProperty("touchMode", touchMode);
        props.setProperty("touchOpacity", Integer.toString(touchOpacity));
        props.setProperty("touchMirror", Boolean.toString(touchMirror));
        props.setProperty("touchScale", Integer.toString(touchScale));
        props.setProperty("haptics", Boolean.toString(haptics));

        props.setProperty("ctrlTapLatch", Boolean.toString(ctrlTapLatch));
        props.setProperty("ctrlTurnQueue", Boolean.toString(ctrlTurnQueue));
        props.setProperty("ctrlCornerGrace", Integer.toString(ctrlCornerGrace));
        props.setProperty("ctrlSteerMode", Integer.toString(ctrlSteerMode));
        props.setProperty("ctrlTurnSnap", Integer.toString(ctrlTurnSnap));
        props.setProperty("ctrlCamStiffness", Integer.toString(ctrlCamStiffness));
        props.setProperty("ctrlLowLatency", Boolean.toString(ctrlLowLatency));
        props.setProperty("touchLayout", touchLayout);
        props.setProperty("smartDpad", Boolean.toString(smartDpad));
        props.setProperty("extraButtons", Boolean.toString(extraButtons));
        props.setProperty("mpPlayerName", sanitizePlayerName(mpPlayerName));
        props.setProperty("mpDirectIp", mpDirectIp != null ? mpDirectIp.trim() : "");
        props.setProperty("mpPort", Integer.toString(Math.max(1024, Math.min(65535, mpPort))));

        File target = prefsFile(ctx);
        File tmp = new File(ctx.getFilesDir(), "snakes_prefs.properties.tmp");
        try (FileOutputStream fos = new FileOutputStream(tmp)) {
            props.store(fos, "Snakes HD Android Preferences");
            fos.getFD().sync();
        } catch (IOException ignored) {
            return;
        }
        if (!tmp.renameTo(target)) {
            // Fallback copy if atomic rename fails
            try (FileInputStream in = new FileInputStream(tmp);
                 FileOutputStream out = new FileOutputStream(target)) {
                byte[] buf = new byte[2048];
                int n;
                while ((n = in.read(buf)) > 0) out.write(buf, 0, n);
            } catch (IOException ignored) {
            }
            tmp.delete();
        }
    }

    /**
     * Build CLI arguments passed to SDL_main via SDLActivity.getArguments().
     */
    public String[] buildNativeArgs(String appDir, String saveDir) {
        List<String> args = new ArrayList<>();
        args.add("--app-dir");
        args.add(appDir);
        args.add("--save-dir");
        args.add(saveDir);
        if (!hdRenderer)   args.add("--software");
        if (!widescreen)   args.add("--no-widescreen");
        if (!hqAudio)      args.add("--raw-audio");
        if (!audioReverb)  args.add("--no-reverb");
        if (audioVolume != 100) {
            args.add("--volume");
            args.add(Integer.toString(Math.max(0, Math.min(100, audioVolume))));
        }
        if (!hdFont)       args.add("--pixel-font");
        if (!highFps)      args.add("--no-high-fps");
        if (!hdFog)        args.add("--no-fog");
        if (!hdShaders)    args.add("--no-hd-shaders");
        if (!hdBloom)      args.add("--no-bloom");
        int msaa = sanitizeMsaa(msaaSamples);
        if (msaa != 4) {
            args.add("--msaa");
            args.add(Integer.toString(msaa));
        }
        if (showFps)       args.add("--fps");
        if (hdSprites == SPRITES_PIXEL)        args.add("--pixel-sprites");
        else if (hdSprites == SPRITES_SMOOTH)  args.add("--smooth-sprites");
        else if (hdSprites == SPRITES_6XBRZ)   args.add("--6xbrz-sprites");
        else if (hdSprites == SPRITES_BICUBIC) args.add("--bicubic-sprites");
        else if (hdSprites == SPRITES_JINC)    args.add("--jinc-sprites");
        else if (hdSprites == SPRITES_MMPX)    args.add("--mmpx-sprites");
        else                                   args.add("--hd-sprites");
        if (skipIntro)     args.add("--skip-intro");

        if (ctrlTapLatch)  args.add("--ctrl-tap-latch");
        if (ctrlTurnQueue) args.add("--ctrl-turn-queue");
        if (ctrlCornerGrace > 0) {
            args.add("--ctrl-corner-grace");
            args.add(Integer.toString(ctrlCornerGrace));
        }
        if (ctrlSteerMode != 0) {
            args.add("--ctrl-steer-mode");
            args.add(Integer.toString(ctrlSteerMode));
        }
        if (ctrlTurnSnap > 0) {
            args.add("--ctrl-turn-snap");
            args.add(Integer.toString(ctrlTurnSnap));
        }
        if (ctrlCamStiffness != 35) {
            args.add("--ctrl-cam-stiffness");
            args.add(Integer.toString(ctrlCamStiffness));
        }
        if (ctrlLowLatency) args.add("--ctrl-low-latency");

        args.add("--mp-name");
        args.add(sanitizePlayerName(mpPlayerName));
        if (mpDirectIp != null && !mpDirectIp.trim().isEmpty()) {
            args.add("--mp-host");
            args.add(mpDirectIp.trim());
        }
        if (mpPort >= 1024 && mpPort <= 65535 && mpPort != 26450) {
            args.add("--mp-port");
            args.add(Integer.toString(mpPort));
        }
        return args.toArray(new String[0]);
    }

    public int touchModeToInt() {
        if (TOUCH_ALWAYS.equals(touchMode)) return 1;
        if (TOUCH_HIDDEN.equals(touchMode)) return 2;
        return 0;
    }

    public static String touchModeFromInt(int v) {
        if (v == 1) return TOUCH_ALWAYS;
        if (v == 2) return TOUCH_HIDDEN;
        return TOUCH_AUTO;
    }

    public int touchLayoutToInt() {
        if (LAYOUT_SPLIT.equals(touchLayout)) return 1;
        if (LAYOUT_SWIPE.equals(touchLayout)) return 2;
        return 0;
    }

    public static String touchLayoutFromInt(int v) {
        if (v == 1) return LAYOUT_SPLIT;
        if (v == 2) return LAYOUT_SWIPE;
        return LAYOUT_DPAD;
    }

    public void pushTouchToNative() {
        SnakesNative.nativeSetTouchConfig(
                touchModeToInt(), touchLayoutToInt(),
                smartDpad, extraButtons,
                Math.max(80, Math.min(125, touchScale)),
                Math.max(30, Math.min(100, touchOpacity)),
                touchMirror, haptics);
    }

    public void pushMultiplayerToNative() {
        SnakesNative.nativeSetMultiplayerConfig(
                sanitizePlayerName(mpPlayerName),
                mpDirectIp != null ? mpDirectIp.trim() : "",
                Math.max(1024, Math.min(65535, mpPort)));
    }

    public void applyFromNativeArray(int[] arr) {
        if (arr == null || arr.length < 29) return;
        hdRenderer       = (arr[0] != 0);
        widescreen       = (arr[1] != 0);
        hqAudio          = (arr[2] != 0);
        audioReverb      = (arr[3] != 0);
        audioVolume      = Math.max(0, Math.min(100, arr[4]));
        hdFont           = (arr[5] != 0);
        highFps          = (arr[6] != 0);
        hdFog            = (arr[7] != 0);
        hdShaders        = (arr[8] != 0);
        hdBloom          = (arr[9] != 0);
        msaaSamples      = sanitizeMsaa(arr[10]);
        showFps          = (arr[11] != 0);
        hdSprites        = Math.max(SPRITES_PIXEL, Math.min(SPRITES_MAX, arr[12]));
        skipIntro        = (arr[13] != 0);
        ctrlTapLatch     = (arr[14] != 0);
        ctrlTurnQueue    = (arr[15] != 0);
        ctrlCornerGrace  = Math.max(0, Math.min(2, arr[16]));
        ctrlSteerMode    = Math.max(0, Math.min(2, arr[17]));
        ctrlTurnSnap     = Math.max(0, Math.min(100, arr[18]));
        ctrlCamStiffness = Math.max(35, Math.min(100, arr[19]));
        ctrlLowLatency   = (arr[20] != 0);
        touchMode        = touchModeFromInt(arr[21]);
        touchLayout      = touchLayoutFromInt(arr[22]);
        smartDpad        = (arr[23] != 0);
        extraButtons     = (arr[24] != 0);
        touchScale       = Math.max(80, Math.min(125, arr[25]));
        touchOpacity     = Math.max(30, Math.min(100, arr[26]));
        touchMirror      = (arr[27] != 0);
        haptics          = (arr[28] != 0);
        if (arr.length >= 30 && arr[29] >= 1024 && arr[29] <= 65535) {
            mpPort = arr[29];
        }
    }

    public void pushToNative() {
        SnakesNative.nativeSetConfig(
                hdRenderer, widescreen, hqAudio, audioReverb,
                Math.max(0, Math.min(100, audioVolume)),
                hdFont, highFps, hdFog, hdShaders,
                hdBloom, sanitizeMsaa(msaaSamples), showFps,
                Math.max(SPRITES_PIXEL, Math.min(SPRITES_MAX, hdSprites)));
        SnakesNative.nativeSetControls(
                ctrlTapLatch, ctrlTurnQueue, ctrlCornerGrace, ctrlSteerMode,
                ctrlTurnSnap, ctrlCamStiffness, ctrlLowLatency);
        pushTouchToNative();
        pushMultiplayerToNative();
    }
}
