package com.snakesdecomp.android;

import android.content.Context;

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

    public boolean hdRenderer    = true;
    public boolean widescreen    = true;
    public boolean hqAudio       = true;
    public boolean hdFont        = true;
    public boolean highFps       = true;
    public boolean hdFog         = true;
    public boolean smoothSprites = false;
    public boolean skipIntro     = false;

    public String  touchMode     = TOUCH_AUTO;
    public int     touchOpacity  = 72; // 30..100% (used for translucent landscape controls)
    public boolean haptics       = true;

    private static File prefsFile(Context ctx) {
        return new File(ctx.getFilesDir(), "snakes_prefs.properties");
    }

    public static GamePrefs load(Context ctx) {
        GamePrefs p = new GamePrefs();
        File f = prefsFile(ctx);
        if (!f.isFile()) return p;
        Properties props = new Properties();
        try (FileInputStream fis = new FileInputStream(f)) {
            props.load(fis);
            p.hdRenderer    = Boolean.parseBoolean(props.getProperty("hdRenderer", "true"));
            p.widescreen    = Boolean.parseBoolean(props.getProperty("widescreen", "true"));
            p.hqAudio       = Boolean.parseBoolean(props.getProperty("hqAudio", "true"));
            p.hdFont        = Boolean.parseBoolean(props.getProperty("hdFont", "true"));
            p.highFps       = Boolean.parseBoolean(props.getProperty("highFps", "true"));
            p.hdFog         = Boolean.parseBoolean(props.getProperty("hdFog", "true"));
            p.smoothSprites = Boolean.parseBoolean(props.getProperty("smoothSprites", "false"));
            p.skipIntro     = Boolean.parseBoolean(props.getProperty("skipIntro", "false"));
            p.touchMode     = props.getProperty("touchMode", TOUCH_AUTO);
            if (!TOUCH_AUTO.equals(p.touchMode) && !TOUCH_ALWAYS.equals(p.touchMode) && !TOUCH_HIDDEN.equals(p.touchMode)) {
                p.touchMode = TOUCH_AUTO;
            }
            try {
                p.touchOpacity = Integer.parseInt(props.getProperty("touchOpacity", "72"));
            } catch (NumberFormatException ignored) {
                p.touchOpacity = 72;
            }
            p.touchOpacity = Math.max(30, Math.min(100, p.touchOpacity));
            p.haptics = Boolean.parseBoolean(props.getProperty("haptics", "true"));
        } catch (IOException ignored) {
        }
        return p;
    }

    public void save(Context ctx) {
        Properties props = new Properties();
        props.setProperty("hdRenderer", Boolean.toString(hdRenderer));
        props.setProperty("widescreen", Boolean.toString(widescreen));
        props.setProperty("hqAudio", Boolean.toString(hqAudio));
        props.setProperty("hdFont", Boolean.toString(hdFont));
        props.setProperty("highFps", Boolean.toString(highFps));
        props.setProperty("hdFog", Boolean.toString(hdFog));
        props.setProperty("smoothSprites", Boolean.toString(smoothSprites));
        props.setProperty("skipIntro", Boolean.toString(skipIntro));
        props.setProperty("touchMode", touchMode);
        props.setProperty("touchOpacity", Integer.toString(touchOpacity));
        props.setProperty("haptics", Boolean.toString(haptics));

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
        if (!hdFont)       args.add("--pixel-font");
        if (!highFps)      args.add("--no-high-fps");
        if (!hdFog)        args.add("--no-fog");
        if (smoothSprites) args.add("--smooth-sprites");
        if (skipIntro)     args.add("--skip-intro");
        return args.toArray(new String[0]);
    }

    public void pushToNative() {
        SnakesNative.nativeSetConfig(
                hdRenderer, widescreen, hqAudio, hdFont, highFps, hdFog, smoothSprites);
    }
}
