package com.snakesdecomp.android;

/**
 * JNI bridge to native Snakes runtime (src/platform/android_bridge.c).
 */
public final class SnakesNative {
    // Symbian S60 / N-Gage scan codes & key codes (matching src/main.c)
    public static final int SCAN_LEFT      = 14;
    public static final int KEY_LEFT       = 0xF807;

    public static final int SCAN_RIGHT     = 15;
    public static final int KEY_RIGHT      = 0xF808;

    public static final int SCAN_UP        = 16;
    public static final int KEY_UP         = 0xF809;

    public static final int SCAN_DOWN      = 17;
    public static final int KEY_DOWN       = 0xF80A;

    public static final int SCAN_SELECT    = 167;
    public static final int KEY_SELECT     = 0xF845;

    public static final int SCAN_SOFT_L    = 164;
    public static final int KEY_SOFT_L     = 0xF842;

    public static final int SCAN_SOFT_R    = 165;
    public static final int KEY_SOFT_R     = 0xF843;

    public static final int SCAN_BOOST     = '5';
    public static final int KEY_BOOST      = '5';

    public static final int SCAN_SECONDARY = '7';
    public static final int KEY_SECONDARY  = '7';

    public static final int SCAN_SHARP     = '2';
    public static final int KEY_SHARP      = '2';

    public static final int SCAN_CAMERA    = '3';
    public static final int KEY_CAMERA     = '3';

    public static final int SCAN_BRAKE     = '8';
    public static final int KEY_BRAKE      = '8';

    public static final int SCAN_BACKSPACE = 1;
    public static final int KEY_BACKSPACE  = 8;

    public static final int RT_FLAG_IN_GAMEPLAY = 1;
    public static final int RT_FLAG_HEX_ARENA   = 2;
    public static final int RT_FLAG_IN_MENU     = 4;

    public static final int HAPTIC_NONE   = 0;
    public static final int HAPTIC_PICKUP = 1;
    public static final int HAPTIC_BOOST  = 2;
    public static final int HAPTIC_COMBO  = 3;
    public static final int HAPTIC_WALL   = 4;
    public static final int HAPTIC_DEATH  = 5;
    public static final int HAPTIC_UI_TAP = 6;

    public static final int FILE_ACT_NONE          = 0;
    public static final int FILE_ACT_EXPORT_SAVES  = 1;
    public static final int FILE_ACT_IMPORT_SAVES  = 2;
    public static final int FILE_ACT_IMPORT_PKG    = 3;
    public static final int FILE_ACT_IMPORT_FOLDER = 4;
    public static final int FILE_ACT_REMOVE_FILES  = 5;
    public static final int FILE_ACT_EDIT_MP_NAME  = 6;
    public static final int FILE_ACT_EDIT_MP_IP    = 7;
    public static final int FILE_ACT_SEND_GAME     = 8;

    public static final int FILES_TONE_NORMAL      = 0;
    public static final int FILES_TONE_OK          = 1;
    public static final int FILES_TONE_ERROR       = 2;

    public static final int SEND_STATE_IDLE        = 0;
    public static final int SEND_STATE_WORKING     = 1;
    public static final int SEND_STATE_READY       = 2;
    public static final int SEND_STATE_ERROR       = 3;

    private SnakesNative() {}

    public static native void nativeSendKey(int scanCode, int keyCode, boolean pressed);
    public static native void nativeReleaseAllKeys();
    public static native void nativeSetConfig(
            boolean hdRenderer,
            boolean widescreen,
            boolean hqAudio,
            boolean audioReverb,
            int audioVolume,
            boolean hdFont,
            boolean highFps,
            boolean hdFog,
            boolean hdShaders,
            boolean hdBloom,
            int msaaSamples,
            boolean showFps,
            int hdSprites
    );
    public static native void nativeSetControls(
            boolean tapLatch,
            boolean turnQueue,
            int cornerGrace,
            int steerMode,
            int turnSnap,
            int camStiffness,
            boolean lowLatency
    );
    public static native void nativeSetViewportRect(int x, int y, int w, int h);
    public static native void nativeSetSafeInsets(int left, int top, int right, int bottom, float density);
    public static native void nativeSetJavaGamepadPresent(boolean present);
    public static native void nativeSetSettingsPaused(boolean paused);
    public static native void nativeSetAudioFocus(boolean paused, float duckGain);
    public static native void nativeRequestQuit();
    public static native int  nativeGetGamepadCount();
    public static native int  nativeGetRuntimeFlags();
    public static native int  nativePollHapticEvent();
    public static native void nativeRequestOpenOptions();
    public static native void nativeSetTouchConfig(
            int touchMode,
            int touchLayout,
            boolean smartDpad,
            boolean extraButtons,
            int touchScale,
            int touchOpacity,
            boolean touchMirror,
            boolean haptics
    );
    public static native void  nativeSetMultiplayerConfig(String playerName, String directIp, int port);
    public static native int[] nativePollSavedPrefs();
    public static native int   nativePollFileActionRequest();
    public static native void  nativeSetFilesStatus(String status, int tone, boolean reloadSaves);
    public static native void  nativeSetSendGameStatus(int state, int progressPct, String status);
    public static native String nativeGetLangCode();
}
