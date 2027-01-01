package com.snakesdecomp.android;

import android.app.Dialog;
import android.content.Intent;
import android.graphics.Bitmap;
import android.graphics.Color;
import android.graphics.drawable.ColorDrawable;
import android.net.Uri;
import android.os.Bundle;
import android.view.Gravity;
import android.view.KeyEvent;
import android.view.View;
import android.view.ViewGroup;
import android.view.Window;
import android.widget.FrameLayout;
import android.widget.LinearLayout;
import android.widget.ProgressBar;
import android.widget.ScrollView;
import android.widget.TextView;

import androidx.activity.OnBackPressedCallback;
import androidx.activity.result.ActivityResultLauncher;
import androidx.activity.result.contract.ActivityResultContracts;
import androidx.appcompat.app.AppCompatActivity;
import androidx.core.graphics.Insets;
import androidx.core.view.ViewCompat;
import androidx.core.view.WindowInsetsCompat;

import java.util.concurrent.ExecutorService;
import java.util.concurrent.Executors;

/**
 * Clean, authentic Snakes-styled launcher and setup flow:
 *   - Home: real user-imported mainlogo.spt (or quiet clean-room emblem) + full-bleed
 *     edge-to-edge cobalt pointed-hexagon menu bars (Play Snakes / Options / Game Files)
 *   - Options: focused settings view with smooth animated switches
 *   - Game Files: streamlined N-Gage .ZIP / Symbian S60 .SIS/.SISX importer & save backup/restore
 */
public final class LauncherActivity extends AppCompatActivity {

    public static final String EXTRA_STAY_IN_SETUP = "com.snakesdecomp.android.STAY_IN_SETUP";
    public static final String EXTRA_INITIAL_PAGE  = "com.snakesdecomp.android.INITIAL_PAGE";

    private enum Page { HOME, OPTIONS, FILES }

    private final ExecutorService ioExec = Executors.newSingleThreadExecutor();
    private GamePrefs prefs;
    private Page currentPage = Page.HOME;
    private Bitmap cachedLogoBitmap;

    private SnakesUi.BackdropView backdropView;
    private SnakesUi.LogoHeaderView logoHeader;

    private View pageHome;
    private View pageOptions;
    private View pageFiles;

    // Home page dynamic elements
    private LinearLayout homeReadyStack;
    private LinearLayout homeEmptyStack;
    private TextView homeStatusLine;
    private ProgressBar homeProgress;
    private TextView homeFeedback;

    // Files page dynamic elements
    private TextView filesEditionText;
    private TextView filesSaveText;
    private ProgressBar filesProgress;
    private TextView filesFeedback;
    private SnakesUi.HexBarButton btnFilesImportPkg;
    private SnakesUi.HexBarButton btnFilesImportFolder;
    private SnakesUi.HexBarButton btnFilesExportSaves;
    private SnakesUi.HexBarButton btnFilesImportSaves;
    private SnakesUi.HexBarButton btnFilesRemove;
    private SnakesUi.HexBarButton btnHomeImportPkg;
    private SnakesUi.HexBarButton btnHomeImportFolder;
    private SnakesUi.HexBarButton btnHomePlay;

    // Options controls & switches
    private TextView optPresetBadge;
    private SnakesUi.HexBarButton btnOptPreOrig;
    private SnakesUi.HexBarButton btnOptPreCrisp;
    private SnakesUi.HexBarButton btnOptPreArcade;
    private SnakesUi.HexBarButton btnOptLayDpad;
    private SnakesUi.HexBarButton btnOptLaySplit;
    private SnakesUi.HexBarButton btnOptLaySwipe;
    private SnakesUi.HexBarButton btnOptMsaa0;
    private SnakesUi.HexBarButton btnOptMsaa2;
    private SnakesUi.HexBarButton btnOptMsaa4;
    private SnakesUi.HexBarButton btnOptSprPx;
    private SnakesUi.HexBarButton btnOptSprSmooth;
    private SnakesUi.HexBarButton btnOptSprXbrz;
    private SnakesUi.ToggleRow swSkipIntro;
    private SnakesUi.ToggleRow swHdRenderer;
    private SnakesUi.ToggleRow swWidescreen;
    private SnakesUi.ToggleRow swHighFps;
    private SnakesUi.ToggleRow swHdFog;
    private SnakesUi.ToggleRow swHdShaders;
    private SnakesUi.ToggleRow swHdBloom;
    private SnakesUi.ToggleRow swShowFps;
    private SnakesUi.ToggleRow swHdFont;
    private SnakesUi.ToggleRow swHqAudio;
    private SnakesUi.ToggleRow swAudioReverb;
    private TextView audioVolLabel;
    private SnakesUi.EvolverSlider audioVolSlider;
    private SnakesUi.ToggleRow swHaptics;

    private final ActivityResultLauncher<String[]> packagePicker =
            registerForActivityResult(new ActivityResultContracts.OpenDocument(), this::handlePackageSelected);

    private final ActivityResultLauncher<Uri> folderPicker =
            registerForActivityResult(new ActivityResultContracts.OpenDocumentTree(), this::handleFolderSelected);

    private final ActivityResultLauncher<String> saveExportPicker =
            registerForActivityResult(new ActivityResultContracts.CreateDocument("application/zip"), this::handleSaveExportSelected);

    private final ActivityResultLauncher<String[]> saveImportPicker =
            registerForActivityResult(new ActivityResultContracts.OpenDocument(), this::handleSaveImportSelected);

    @Override
    protected void onCreate(Bundle savedInstanceState) {
        super.onCreate(savedInstanceState);
        prefs = GamePrefs.load(this);

        boolean stayInSetup = getIntent() != null
                && getIntent().getBooleanExtra(EXTRA_STAY_IN_SETUP, false);

        if (!stayInSetup && savedInstanceState == null && GameDataManager.getStatus(this).ready) {
            launchGame(true);
            return;
        }

        getOnBackPressedDispatcher().addCallback(this, new OnBackPressedCallback(true) {
            @Override
            public void handleOnBackPressed() {
                if (currentPage != Page.HOME) {
                    showPage(Page.HOME, true);
                } else {
                    setEnabled(false);
                    getOnBackPressedDispatcher().onBackPressed();
                }
            }
        });

        buildUi();
        syncToggleViews();
        String initPage = getIntent() != null ? getIntent().getStringExtra(EXTRA_INITIAL_PAGE) : null;
        if ("files".equals(initPage)) {
            showPage(Page.FILES, false);
        } else if ("options".equals(initPage)) {
            showPage(Page.OPTIONS, false);
        }
        refreshStatus();
        loadLogoAsync();
    }

    @Override
    protected void onResume() {
        super.onResume();
        if (pageHome != null) {
            prefs = GamePrefs.load(this);
            syncToggleViews();
            refreshStatus();
            loadLogoAsync();
        }
    }

    @Override
    protected void onDestroy() {
        ioExec.shutdownNow();
        if (cachedLogoBitmap != null && !cachedLogoBitmap.isRecycled()) {
            cachedLogoBitmap.recycle();
            cachedLogoBitmap = null;
        }
        super.onDestroy();
    }

    private int dp(float v) {
        return SnakesUi.dp(this, v);
    }

    private void buildUi() {
        FrameLayout root = new FrameLayout(this);
        root.setBackgroundColor(SnakesUi.BG_BLACK);

        backdropView = new SnakesUi.BackdropView(this);
        root.addView(backdropView, new FrameLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.MATCH_PARENT));

        FrameLayout pageHost = new FrameLayout(this);
        root.addView(pageHost, new FrameLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.MATCH_PARENT));

        ViewCompat.setOnApplyWindowInsetsListener(pageHost, (v, insets) -> {
            Insets sys = insets.getInsets(WindowInsetsCompat.Type.systemBars()
                    | WindowInsetsCompat.Type.displayCutout());
            v.setPadding(sys.left, sys.top, sys.right, sys.bottom);
            return insets;
        });

        pageHome = buildHomePage();
        pageOptions = buildOptionsPage();
        pageFiles = buildFilesPage();

        pageHost.addView(pageHome, new FrameLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.MATCH_PARENT));
        pageHost.addView(pageOptions, new FrameLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.MATCH_PARENT));
        pageHost.addView(pageFiles, new FrameLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.MATCH_PARENT));

        showPage(Page.HOME, false);
        setContentView(root);
    }

    private View buildHomePage() {
        ScrollView scroll = makeCleanScroll();

        LinearLayout col = new LinearLayout(this);
        col.setOrientation(LinearLayout.VERTICAL);
        col.setGravity(Gravity.CENTER);
        col.setPadding(0, dp(20), 0, dp(24));
        scroll.addView(col, new ViewGroup.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT));

        logoHeader = new SnakesUi.LogoHeaderView(this);
        LinearLayout.LayoutParams logoLp = new LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT);
        logoLp.bottomMargin = dp(26);
        col.addView(logoHeader, logoLp);

        // ---- Ready Menu Stack (authentic Snakes full-bleed menu bars) ----
        homeReadyStack = new LinearLayout(this);
        homeReadyStack.setOrientation(LinearLayout.VERTICAL);
        col.addView(homeReadyStack, matchWrap());

        btnHomePlay = makeRailButton("Play Snakes", SnakesUi.HexBarButton.Style.PRIMARY, 48f);
        btnHomePlay.setOnClickListener(v -> launchGame(false));
        homeReadyStack.addView(btnHomePlay, railLp(dp(10)));

        SnakesUi.HexBarButton btnHomeOptions = makeRailButton("Options", SnakesUi.HexBarButton.Style.SECONDARY, 46f);
        btnHomeOptions.setOnClickListener(v -> showPage(Page.OPTIONS, true));
        homeReadyStack.addView(btnHomeOptions, railLp(dp(10)));

        SnakesUi.HexBarButton btnHomeFiles = makeRailButton("Game Files", SnakesUi.HexBarButton.Style.SECONDARY, 46f);
        btnHomeFiles.setOnClickListener(v -> showPage(Page.FILES, true));
        homeReadyStack.addView(btnHomeFiles, railLp(dp(10)));

        // ---- First-Launch Empty Stack (direct clean import flow) ----
        homeEmptyStack = new LinearLayout(this);
        homeEmptyStack.setOrientation(LinearLayout.VERTICAL);
        homeEmptyStack.setGravity(Gravity.CENTER_HORIZONTAL);
        col.addView(homeEmptyStack, matchWrap());

        TextView emptyPrompt = new TextView(this);
        emptyPrompt.setText("Import your N-Gage or Symbian S60 game files to play");
        emptyPrompt.setGravity(Gravity.CENTER);
        emptyPrompt.setTextColor(SnakesUi.TEXT_PERIWINKLE);
        emptyPrompt.setTextSize(13.5f);
        emptyPrompt.setTypeface(SnakesUi.mediumTypeface());
        emptyPrompt.setPadding(dp(28), 0, dp(28), dp(18));
        homeEmptyStack.addView(emptyPrompt, matchWrap());

        btnHomeImportPkg = makeRailButton("Import .ZIP / .SIS / .SISX", SnakesUi.HexBarButton.Style.PRIMARY, 48f);
        btnHomeImportPkg.setOnClickListener(v -> launchPackagePicker());
        homeEmptyStack.addView(btnHomeImportPkg, railLp(dp(10)));

        btnHomeImportFolder = makeRailButton("Import Game Folder", SnakesUi.HexBarButton.Style.SECONDARY, 46f);
        btnHomeImportFolder.setOnClickListener(v -> folderPicker.launch(null));
        homeEmptyStack.addView(btnHomeImportFolder, railLp(dp(10)));

        SnakesUi.HexBarButton btnEmptyOptions = makeRailButton("Options", SnakesUi.HexBarButton.Style.SECONDARY, 46f);
        btnEmptyOptions.setOnClickListener(v -> showPage(Page.OPTIONS, true));
        homeEmptyStack.addView(btnEmptyOptions, railLp(dp(10)));

        homeProgress = makeProgressBar();
        homeEmptyStack.addView(homeProgress, centeredBoxLp(dp(14), dp(4)));

        homeFeedback = makeFeedbackView();
        homeEmptyStack.addView(homeFeedback, centeredBoxLp(dp(10), dp(4)));

        // Quiet centered status footer
        homeStatusLine = new TextView(this);
        homeStatusLine.setGravity(Gravity.CENTER);
        homeStatusLine.setTextColor(SnakesUi.TEXT_PERIWINKLE);
        homeStatusLine.setTextSize(12.5f);
        homeStatusLine.setTypeface(SnakesUi.mediumTypeface());
        homeStatusLine.setShadowLayer(dp(4), 0f, dp(1), Color.BLACK);
        homeStatusLine.setPadding(dp(24), dp(22), dp(24), 0);
        col.addView(homeStatusLine, matchWrap());

        return scroll;
    }

    private View buildOptionsPage() {
        ScrollView scroll = makeCleanScroll();

        LinearLayout outer = new LinearLayout(this);
        outer.setOrientation(LinearLayout.VERTICAL);
        outer.setGravity(Gravity.CENTER_HORIZONTAL);
        outer.setPadding(0, dp(10), 0, dp(24));
        scroll.addView(outer, matchWrap());

        outer.addView(SnakesUi.makePageTitle(this, "Options"));

        LinearLayout panel = makePanel();
        outer.addView(panel, centeredPanelLp(dp(18)));

        // Controls Preset + Touch Layout quick selectors (full Controls Lab available live in-game)
        LinearLayout preHdr = new LinearLayout(this);
        preHdr.setOrientation(LinearLayout.HORIZONTAL);
        preHdr.setGravity(Gravity.CENTER_VERTICAL);
        preHdr.setPadding(dp(4), dp(4), dp(4), dp(6));

        TextView preTitle = new TextView(this);
        preTitle.setText("CONTROLS PRESET");
        preTitle.setTextColor(SnakesUi.TEXT_PERIWINKLE);
        preTitle.setTextSize(12f);
        preTitle.setTypeface(SnakesUi.boldTypeface());
        preTitle.setLetterSpacing(0.08f);
        preHdr.addView(preTitle, new LinearLayout.LayoutParams(
                0, ViewGroup.LayoutParams.WRAP_CONTENT, 1f));

        optPresetBadge = new TextView(this);
        optPresetBadge.setTextSize(11.5f);
        optPresetBadge.setTypeface(SnakesUi.mediumTypeface());
        preHdr.addView(optPresetBadge);
        panel.addView(preHdr);

        btnOptPreOrig   = makeOptSegBtn("Original");
        btnOptPreCrisp  = makeOptSegBtn("Crisp");
        btnOptPreArcade = makeOptSegBtn("Arcade");
        btnOptPreOrig.setOnClickListener(v -> {
            prefs.applyPresetOriginal();
            prefs.save(this);
            syncToggleViews();
        });
        btnOptPreCrisp.setOnClickListener(v -> {
            prefs.applyPresetCrisp();
            prefs.save(this);
            syncToggleViews();
        });
        btnOptPreArcade.setOnClickListener(v -> {
            prefs.applyPresetArcade();
            if (GamePrefs.LAYOUT_SPLIT.equals(prefs.touchLayout)) {
                prefs.touchLayout = GamePrefs.LAYOUT_DPAD;
            }
            prefs.save(this);
            syncToggleViews();
        });
        panel.addView(makeOptSegRow(btnOptPreOrig, btnOptPreCrisp, btnOptPreArcade));

        panel.addView(SnakesUi.makeSectionLabel(this, "TOUCH LAYOUT", 12, 6));

        btnOptLayDpad  = makeOptSegBtn("D-Pad");
        btnOptLaySplit = makeOptSegBtn("L/R Pads");
        btnOptLaySwipe = makeOptSegBtn("Swipe/Tap");
        btnOptLayDpad.setOnClickListener(v -> {
            prefs.touchLayout = GamePrefs.LAYOUT_DPAD;
            prefs.save(this);
            syncToggleViews();
        });
        btnOptLaySplit.setOnClickListener(v -> {
            prefs.touchLayout = GamePrefs.LAYOUT_SPLIT;
            if (prefs.ctrlSteerMode == GamePrefs.STEER_4WAY_FIXED) {
                prefs.ctrlSteerMode = GamePrefs.STEER_RELATIVE;
            }
            prefs.save(this);
            syncToggleViews();
        });
        btnOptLaySwipe.setOnClickListener(v -> {
            prefs.touchLayout = GamePrefs.LAYOUT_SWIPE;
            prefs.save(this);
            syncToggleViews();
        });
        panel.addView(makeOptSegRow(btnOptLayDpad, btnOptLaySplit, btnOptLaySwipe));

        TextView labNote = new TextView(this);
        labNote.setText("Tune every steering, camera & touch slider live in-game via the gear button");
        labNote.setTextColor(SnakesUi.TEXT_MUTED);
        labNote.setTextSize(11.5f);
        labNote.setPadding(dp(4), dp(6), dp(4), dp(10));
        panel.addView(labNote);
        panel.addView(SnakesUi.makeDivider(this));

        swSkipIntro = new SnakesUi.ToggleRow(this, "Skip Intro Logos",
                "Boot straight to the menu", prefs.skipIntro, v -> {
            prefs.skipIntro = v;
            prefs.save(this);
        });
        panel.addView(swSkipIntro);
        panel.addView(SnakesUi.makeDivider(this));

        swHdRenderer = new SnakesUi.ToggleRow(this, "HD OpenGL Renderer",
                "MSAA 3D polygons vs original 176×208", prefs.hdRenderer, v -> {
            prefs.hdRenderer = v;
            prefs.save(this);
        });
        panel.addView(swHdRenderer);
        panel.addView(SnakesUi.makeDivider(this));

        swWidescreen = new SnakesUi.ToggleRow(this, "Widescreen Landscape",
                "Expand 3D field of view when rotated", prefs.widescreen, v -> {
            prefs.widescreen = v;
            prefs.save(this);
        });
        panel.addView(swWidescreen);
        panel.addView(SnakesUi.makeDivider(this));

        swHighFps = new SnakesUi.ToggleRow(this, "High-FPS Interpolation",
                "Smooth 60/120 Hz camera & snake motion", prefs.highFps, v -> {
            prefs.highFps = v;
            prefs.save(this);
        });
        panel.addView(swHighFps);
        panel.addView(SnakesUi.makeDivider(this));

        swHdFog = new SnakesUi.ToggleRow(this, "Horizon Fog & Wrap",
                "Distance fog and toroidal arena edges", prefs.hdFog, v -> {
            prefs.hdFog = v;
            prefs.save(this);
        });
        panel.addView(swHdFog);
        panel.addView(SnakesUi.makeDivider(this));

        swHdShaders = new SnakesUi.ToggleRow(this, "HD Lighting & Backdrop",
                "Smooth 24-bit sheen, cyber-glass tiles & starfield", prefs.hdShaders, v -> {
            prefs.hdShaders = v;
            prefs.save(this);
        });
        panel.addView(swHdShaders);
        panel.addView(SnakesUi.makeDivider(this));

        swHdBloom = new SnakesUi.ToggleRow(this, "Neon Bloom",
                "Dual-scale screen-blended glow on lit 3D neon", prefs.hdBloom, v -> {
            prefs.hdBloom = v;
            prefs.save(this);
        });
        panel.addView(swHdBloom);
        panel.addView(SnakesUi.makeDivider(this));

        panel.addView(SnakesUi.makeSectionLabel(this, "ANTI-ALIASING (MSAA)", 10, 6));
        btnOptMsaa0 = makeOptSegBtn("Off");
        btnOptMsaa2 = makeOptSegBtn("2x");
        btnOptMsaa4 = makeOptSegBtn("4x");
        btnOptMsaa0.setOnClickListener(v -> {
            prefs.msaaSamples = 0;
            prefs.save(this);
            syncToggleViews();
        });
        btnOptMsaa2.setOnClickListener(v -> {
            prefs.msaaSamples = 2;
            prefs.save(this);
            syncToggleViews();
        });
        btnOptMsaa4.setOnClickListener(v -> {
            prefs.msaaSamples = 4;
            prefs.save(this);
            syncToggleViews();
        });
        LinearLayout msaaRow = makeOptSegRow(btnOptMsaa0, btnOptMsaa2, btnOptMsaa4);
        LinearLayout.LayoutParams msaaLp = matchWrap();
        msaaLp.bottomMargin = dp(8);
        panel.addView(msaaRow, msaaLp);
        panel.addView(SnakesUi.makeDivider(this));

        swShowFps = new SnakesUi.ToggleRow(this, "FPS & Frame-Time HUD",
                "Compact performance badge at bottom center", prefs.showFps, v -> {
            prefs.showFps = v;
            prefs.save(this);
        });
        panel.addView(swShowFps);
        panel.addView(SnakesUi.makeDivider(this));

        swHdFont = new SnakesUi.ToggleRow(this, "HD Vector Fonts",
                "Crisp FreeType text vs original pixel font", prefs.hdFont, v -> {
            prefs.hdFont = v;
            prefs.save(this);
        });
        panel.addView(swHdFont);
        panel.addView(SnakesUi.makeDivider(this));

        panel.addView(SnakesUi.makeSectionLabel(this, "2D SPRITE UPSCALING", 10, 6));
        btnOptSprPx     = makeOptSegBtn("Pixel");
        btnOptSprSmooth = makeOptSegBtn("Smooth");
        btnOptSprXbrz   = makeOptSegBtn("4xBRZ");
        btnOptSprPx.setOnClickListener(v -> {
            prefs.hdSprites = GamePrefs.SPRITES_PIXEL;
            prefs.save(this);
            syncToggleViews();
        });
        btnOptSprSmooth.setOnClickListener(v -> {
            prefs.hdSprites = GamePrefs.SPRITES_SMOOTH;
            prefs.save(this);
            syncToggleViews();
        });
        btnOptSprXbrz.setOnClickListener(v -> {
            prefs.hdSprites = GamePrefs.SPRITES_XBRZ;
            prefs.save(this);
            syncToggleViews();
        });
        LinearLayout sprRow = makeOptSegRow(btnOptSprPx, btnOptSprSmooth, btnOptSprXbrz);
        LinearLayout.LayoutParams sprLp = matchWrap();
        sprLp.bottomMargin = dp(8);
        panel.addView(sprRow, sprLp);
        panel.addView(SnakesUi.makeDivider(this));

        panel.addView(SnakesUi.makeSectionLabel(this, "AUDIO", 10, 2));

        swHqAudio = new SnakesUi.ToggleRow(this, "HD 44.1 kHz Stereo Audio",
                "15-voice stereo mixer, exciter & smooth resampling", prefs.hqAudio, v -> {
            prefs.hqAudio = v;
            prefs.save(this);
        });
        panel.addView(swHqAudio);
        panel.addView(SnakesUi.makeDivider(this));

        swAudioReverb = new SnakesUi.ToggleRow(this, "Studio Space Reverb",
                "Cyber-arcade stereo room ambience (HD audio)", prefs.audioReverb, v -> {
            prefs.audioReverb = v;
            prefs.save(this);
        });
        panel.addView(swAudioReverb);
        panel.addView(SnakesUi.makeDivider(this));

        audioVolLabel = new TextView(this);
        audioVolLabel.setTextColor(SnakesUi.TEXT_WHITE);
        audioVolLabel.setTextSize(13.5f);
        audioVolLabel.setTypeface(SnakesUi.mediumTypeface());
        audioVolLabel.setPadding(dp(4), dp(8), dp(4), dp(0));
        panel.addView(audioVolLabel);

        TextView audioVolSub = new TextView(this);
        audioVolSub.setText("0% mutes game audio and lets background music keep playing");
        audioVolSub.setTextColor(SnakesUi.TEXT_MUTED);
        audioVolSub.setTextSize(11.5f);
        audioVolSub.setPadding(dp(4), dp(1), dp(4), dp(2));
        panel.addView(audioVolSub);

        audioVolSlider = new SnakesUi.EvolverSlider(
                this, 0, 100, prefs.audioVolume, (val, finalCommit) -> {
            prefs.audioVolume = val;
            audioVolLabel.setText(val <= 0 ? "Master Volume: Muted" : "Master Volume: " + val + "%");
            if (finalCommit) {
                prefs.save(this);
            }
        });
        panel.addView(audioVolSlider);
        panel.addView(SnakesUi.makeDivider(this));

        swHaptics = new SnakesUi.ToggleRow(this, "Haptics & Vibration",
                "Tactile feedback on controls, pickups & hits", prefs.haptics, v -> {
            prefs.haptics = v;
            prefs.save(this);
        });
        panel.addView(swHaptics);

        SnakesUi.HexBarButton btnBack = makeRailButton("Back", SnakesUi.HexBarButton.Style.PRIMARY, 46f);
        btnBack.setOnClickListener(v -> showPage(Page.HOME, true));
        outer.addView(btnBack, railLp(0));

        return scroll;
    }

    private View buildFilesPage() {
        ScrollView scroll = makeCleanScroll();

        LinearLayout outer = new LinearLayout(this);
        outer.setOrientation(LinearLayout.VERTICAL);
        outer.setGravity(Gravity.CENTER_HORIZONTAL);
        outer.setPadding(0, dp(10), 0, dp(24));
        scroll.addView(outer, matchWrap());

        outer.addView(SnakesUi.makePageTitle(this, "Game Files"));

        LinearLayout infoPanel = makePanel();
        outer.addView(infoPanel, centeredPanelLp(dp(18)));

        filesEditionText = new TextView(this);
        filesEditionText.setTextColor(SnakesUi.TEXT_WHITE);
        filesEditionText.setTextSize(14f);
        filesEditionText.setTypeface(SnakesUi.mediumTypeface());
        filesEditionText.setLineSpacing(dp(2.5f), 1f);
        infoPanel.addView(filesEditionText);

        filesSaveText = new TextView(this);
        filesSaveText.setTextColor(SnakesUi.TEXT_MUTED);
        filesSaveText.setTextSize(12.5f);
        filesSaveText.setPadding(0, dp(6), 0, 0);
        infoPanel.addView(filesSaveText);

        filesProgress = makeProgressBar();
        LinearLayout.LayoutParams fpLp = matchWrap();
        fpLp.topMargin = dp(10);
        infoPanel.addView(filesProgress, fpLp);

        filesFeedback = makeFeedbackView();
        LinearLayout.LayoutParams ffLp = matchWrap();
        ffLp.topMargin = dp(10);
        infoPanel.addView(filesFeedback, ffLp);

        btnFilesImportPkg = makeRailButton("Import .ZIP / .SIS / .SISX", SnakesUi.HexBarButton.Style.SECONDARY, 46f);
        btnFilesImportPkg.setOnClickListener(v -> launchPackagePicker());
        outer.addView(btnFilesImportPkg, railLp(dp(10)));

        btnFilesImportFolder = makeRailButton("Import Game Folder", SnakesUi.HexBarButton.Style.SECONDARY, 46f);
        btnFilesImportFolder.setOnClickListener(v -> folderPicker.launch(null));
        outer.addView(btnFilesImportFolder, railLp(dp(10)));

        btnFilesExportSaves = makeRailButton("Export Save Backup (.ZIP)", SnakesUi.HexBarButton.Style.SECONDARY, 44f);
        btnFilesExportSaves.setOnClickListener(v -> saveExportPicker.launch("snakes-saves-backup.zip"));
        outer.addView(btnFilesExportSaves, railLp(dp(10)));

        btnFilesImportSaves = makeRailButton("Import Save Backup (.ZIP)", SnakesUi.HexBarButton.Style.SECONDARY, 44f);
        btnFilesImportSaves.setOnClickListener(v -> saveImportPicker.launch(new String[] { "application/zip", "*/*" }));
        outer.addView(btnFilesImportSaves, railLp(dp(10)));

        btnFilesRemove = makeRailButton("Remove Game Files", SnakesUi.HexBarButton.Style.DANGER, 46f);
        btnFilesRemove.setOnClickListener(v -> confirmClearData());
        outer.addView(btnFilesRemove, railLp(dp(10)));

        SnakesUi.HexBarButton btnBack = makeRailButton("Back", SnakesUi.HexBarButton.Style.PRIMARY, 46f);
        btnBack.setOnClickListener(v -> showPage(Page.HOME, true));
        LinearLayout.LayoutParams backLp = railLp(0);
        backLp.topMargin = dp(6);
        outer.addView(btnBack, backLp);

        return scroll;
    }

    @Override
    public boolean onKeyDown(int keyCode, KeyEvent event) {
        if (keyCode == KeyEvent.KEYCODE_BUTTON_B && currentPage != Page.HOME) {
            showPage(Page.HOME, true);
            return true;
        }
        return super.onKeyDown(keyCode, event);
    }

    private void showPage(Page target, boolean animate) {
        currentPage = target;
        View[] pages = { pageHome, pageOptions, pageFiles };
        Page[] ids = { Page.HOME, Page.OPTIONS, Page.FILES };
        for (int i = 0; i < pages.length; i++) {
            View v = pages[i];
            if (v == null) continue;
            if (ids[i] == target) {
                v.setVisibility(View.VISIBLE);
                if (animate) {
                    v.setAlpha(0f);
                    v.animate().alpha(1f).setDuration(150L).start();
                } else {
                    v.setAlpha(1f);
                }
            } else {
                v.animate().cancel();
                v.setVisibility(View.GONE);
            }
        }
        // Keep D-pad / gamepad focus anchored to the visible page
        View focusTarget = null;
        if (target == Page.HOME) {
            focusTarget = (homeReadyStack != null && homeReadyStack.getVisibility() == View.VISIBLE)
                    ? btnHomePlay : btnHomeImportPkg;
        } else if (target == Page.OPTIONS) {
            focusTarget = btnOptPreCrisp;
        } else if (target == Page.FILES) {
            focusTarget = btnFilesImportPkg;
        }
        if (focusTarget != null) {
            final View ft = focusTarget;
            ft.post(() -> {
                if (!ft.isInTouchMode()) ft.requestFocus();
            });
        }
    }

    private ScrollView makeCleanScroll() {
        ScrollView s = new ScrollView(this);
        s.setBackgroundColor(Color.TRANSPARENT);
        s.setFillViewport(true);
        s.setVerticalScrollBarEnabled(false);
        return s;
    }

    private LinearLayout makePanel() {
        LinearLayout p = new LinearLayout(this);
        p.setOrientation(LinearLayout.VERTICAL);
        p.setBackground(new SnakesUi.ChamferedPanelDrawable(
                this, SnakesUi.PANEL_FILL, SnakesUi.PANEL_BORDER, 10f));
        p.setPadding(dp(16), dp(12), dp(16), dp(12));
        return p;
    }

    private SnakesUi.HexBarButton makeRailButton(String label, SnakesUi.HexBarButton.Style style, float heightDp) {
        SnakesUi.HexBarButton b = new SnakesUi.HexBarButton(this, label, style);
        b.setShowRails(true);
        b.setBarHeightDp(heightDp);
        return b;
    }

    private ProgressBar makeProgressBar() {
        ProgressBar pb = new ProgressBar(this, null, android.R.attr.progressBarStyleHorizontal);
        pb.setIndeterminate(true);
        pb.setVisibility(View.GONE);
        return pb;
    }

    private TextView makeFeedbackView() {
        TextView tv = new TextView(this);
        tv.setTextSize(12.5f);
        tv.setLineSpacing(dp(2), 1f);
        tv.setPadding(dp(12), dp(9), dp(12), dp(9));
        tv.setVisibility(View.GONE);
        return tv;
    }

    private LinearLayout.LayoutParams matchWrap() {
        return new LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT);
    }

    private LinearLayout.LayoutParams railLp(int bottomMarginPx) {
        LinearLayout.LayoutParams lp = new LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT);
        lp.bottomMargin = bottomMarginPx;
        return lp;
    }

    private LinearLayout.LayoutParams centeredPanelLp(int bottomMarginPx) {
        int maxW = Math.min(getResources().getDisplayMetrics().widthPixels - dp(32), dp(500));
        LinearLayout.LayoutParams lp = new LinearLayout.LayoutParams(
                Math.max(dp(240), maxW), ViewGroup.LayoutParams.WRAP_CONTENT);
        lp.bottomMargin = bottomMarginPx;
        return lp;
    }

    private LinearLayout.LayoutParams centeredBoxLp(int topMarginPx, int bottomMarginPx) {
        LinearLayout.LayoutParams lp = centeredPanelLp(bottomMarginPx);
        lp.topMargin = topMarginPx;
        return lp;
    }

    private void launchPackagePicker() {
        packagePicker.launch(new String[] { "*/*" });
    }

    private void loadLogoAsync() {
        ioExec.execute(() -> {
            Bitmap bmp = GameLogoLoader.loadMainLogo(this);
            runOnUiThread(() -> {
                if (isFinishing() || isDestroyed()) {
                    if (bmp != null) bmp.recycle();
                    return;
                }
                Bitmap old = cachedLogoBitmap;
                cachedLogoBitmap = bmp;
                if (backdropView != null) backdropView.setLogoBitmap(bmp);
                if (logoHeader != null) logoHeader.setLogoBitmap(bmp);
                if (old != null && old != bmp && !old.isRecycled()) {
                    old.recycle();
                }
            });
        });
    }

    private SnakesUi.HexBarButton makeOptSegBtn(String label) {
        SnakesUi.HexBarButton b = new SnakesUi.HexBarButton(
                this, label, SnakesUi.HexBarButton.Style.SECONDARY);
        b.setShowRails(false);
        b.setBarHeightDp(35f);
        return b;
    }

    private LinearLayout makeOptSegRow(SnakesUi.HexBarButton... buttons) {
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

    private void syncToggleViews() {
        String pre = prefs.currentPresetName();
        if (btnOptPreOrig != null) {
            btnOptPreOrig.setStyle("original".equals(pre)
                    ? SnakesUi.HexBarButton.Style.PRIMARY : SnakesUi.HexBarButton.Style.SECONDARY);
        }
        if (btnOptPreCrisp != null) {
            btnOptPreCrisp.setStyle("crisp".equals(pre)
                    ? SnakesUi.HexBarButton.Style.PRIMARY : SnakesUi.HexBarButton.Style.SECONDARY);
        }
        if (btnOptPreArcade != null) {
            btnOptPreArcade.setStyle("arcade".equals(pre)
                    ? SnakesUi.HexBarButton.Style.PRIMARY : SnakesUi.HexBarButton.Style.SECONDARY);
        }
        if (optPresetBadge != null) {
            if ("original".equals(pre)) {
                optPresetBadge.setText("Original");
                optPresetBadge.setTextColor(SnakesUi.TEXT_PERIWINKLE);
            } else if ("crisp".equals(pre)) {
                optPresetBadge.setText("Crisp");
                optPresetBadge.setTextColor(SnakesUi.ACCENT_GREEN);
            } else if ("arcade".equals(pre)) {
                optPresetBadge.setText("Arcade");
                optPresetBadge.setTextColor(SnakesUi.ACCENT_CYAN);
            } else {
                optPresetBadge.setText("Custom");
                optPresetBadge.setTextColor(SnakesUi.EVOLVER_HI);
            }
        }
        if (btnOptLayDpad != null) {
            btnOptLayDpad.setStyle(GamePrefs.LAYOUT_DPAD.equals(prefs.touchLayout)
                    ? SnakesUi.HexBarButton.Style.PRIMARY : SnakesUi.HexBarButton.Style.SECONDARY);
        }
        if (btnOptLaySplit != null) {
            btnOptLaySplit.setStyle(GamePrefs.LAYOUT_SPLIT.equals(prefs.touchLayout)
                    ? SnakesUi.HexBarButton.Style.PRIMARY : SnakesUi.HexBarButton.Style.SECONDARY);
        }
        if (btnOptLaySwipe != null) {
            btnOptLaySwipe.setStyle(GamePrefs.LAYOUT_SWIPE.equals(prefs.touchLayout)
                    ? SnakesUi.HexBarButton.Style.PRIMARY : SnakesUi.HexBarButton.Style.SECONDARY);
        }
        if (btnOptMsaa0 != null) {
            btnOptMsaa0.setStyle(prefs.msaaSamples == 0
                    ? SnakesUi.HexBarButton.Style.PRIMARY : SnakesUi.HexBarButton.Style.SECONDARY);
        }
        if (btnOptMsaa2 != null) {
            btnOptMsaa2.setStyle(prefs.msaaSamples == 2
                    ? SnakesUi.HexBarButton.Style.PRIMARY : SnakesUi.HexBarButton.Style.SECONDARY);
        }
        if (btnOptMsaa4 != null) {
            btnOptMsaa4.setStyle(prefs.msaaSamples >= 4
                    ? SnakesUi.HexBarButton.Style.PRIMARY : SnakesUi.HexBarButton.Style.SECONDARY);
        }
        if (btnOptSprPx != null) {
            btnOptSprPx.setStyle(prefs.hdSprites == GamePrefs.SPRITES_PIXEL
                    ? SnakesUi.HexBarButton.Style.PRIMARY : SnakesUi.HexBarButton.Style.SECONDARY);
        }
        if (btnOptSprSmooth != null) {
            btnOptSprSmooth.setStyle(prefs.hdSprites == GamePrefs.SPRITES_SMOOTH
                    ? SnakesUi.HexBarButton.Style.PRIMARY : SnakesUi.HexBarButton.Style.SECONDARY);
        }
        if (btnOptSprXbrz != null) {
            btnOptSprXbrz.setStyle(prefs.hdSprites >= GamePrefs.SPRITES_XBRZ
                    ? SnakesUi.HexBarButton.Style.PRIMARY : SnakesUi.HexBarButton.Style.SECONDARY);
        }
        if (swSkipIntro != null)  swSkipIntro.setChecked(prefs.skipIntro);
        if (swHdRenderer != null) swHdRenderer.setChecked(prefs.hdRenderer);
        if (swWidescreen != null) swWidescreen.setChecked(prefs.widescreen);
        if (swHighFps != null)    swHighFps.setChecked(prefs.highFps);
        if (swHdFog != null)      swHdFog.setChecked(prefs.hdFog);
        if (swHdShaders != null)  swHdShaders.setChecked(prefs.hdShaders);
        if (swHdBloom != null)    swHdBloom.setChecked(prefs.hdBloom);
        if (swShowFps != null)    swShowFps.setChecked(prefs.showFps);
        if (swHdFont != null)     swHdFont.setChecked(prefs.hdFont);
        if (swHqAudio != null)    swHqAudio.setChecked(prefs.hqAudio);
        if (swAudioReverb != null) swAudioReverb.setChecked(prefs.audioReverb);
        if (audioVolLabel != null) {
            audioVolLabel.setText(prefs.audioVolume <= 0
                    ? "Master Volume: Muted"
                    : "Master Volume: " + prefs.audioVolume + "%");
        }
        if (audioVolSlider != null) audioVolSlider.setValue(prefs.audioVolume);
        if (swHaptics != null)    swHaptics.setChecked(prefs.haptics);
    }

    private void setImporting(boolean busy) {
        int vis = busy ? View.VISIBLE : View.GONE;
        if (homeProgress != null) homeProgress.setVisibility(vis);
        if (filesProgress != null) filesProgress.setVisibility(vis);
        if (btnHomeImportPkg != null) btnHomeImportPkg.setEnabled(!busy);
        if (btnHomeImportFolder != null) btnHomeImportFolder.setEnabled(!busy);
        if (btnFilesImportPkg != null) btnFilesImportPkg.setEnabled(!busy);
        if (btnFilesImportFolder != null) btnFilesImportFolder.setEnabled(!busy);
        if (btnFilesExportSaves != null) btnFilesExportSaves.setEnabled(!busy && GameDataManager.hasSaveFiles(this));
        if (btnFilesImportSaves != null) btnFilesImportSaves.setEnabled(!busy);
        if (btnFilesRemove != null) btnFilesRemove.setEnabled(!busy);
        if (btnHomePlay != null) btnHomePlay.setEnabled(!busy);
    }

    private void showFeedback(boolean ok, String message) {
        TextView[] targets = { homeFeedback, filesFeedback };
        for (TextView tv : targets) {
            if (tv == null) continue;
            tv.setVisibility(View.VISIBLE);
            tv.setText(message);
            if (ok) {
                tv.setBackground(new SnakesUi.ChamferedPanelDrawable(
                        this, Color.argb(220, 12, 34, 28), SnakesUi.ACCENT_GREEN, 8f));
                tv.setTextColor(Color.rgb(190, 248, 214));
            } else {
                tv.setBackground(new SnakesUi.ChamferedPanelDrawable(
                        this, Color.argb(220, 44, 14, 22), SnakesUi.ACCENT_CRIMSON, 8f));
                tv.setTextColor(Color.rgb(255, 200, 208));
            }
        }
    }

    private void clearFeedback() {
        if (homeFeedback != null) homeFeedback.setVisibility(View.GONE);
        if (filesFeedback != null) filesFeedback.setVisibility(View.GONE);
    }

    private void refreshStatus() {
        GameDataManager.DataStatus st = GameDataManager.getStatus(this);
        String saves = GameDataManager.getSaveSummary(this);
        boolean hasSaves = GameDataManager.hasSaveFiles(this);

        if (st.ready) {
            homeReadyStack.setVisibility(View.VISIBLE);
            homeEmptyStack.setVisibility(View.GONE);
            btnHomePlay.setEnabled(true);
            homeStatusLine.setText(st.shortLabel);
            btnFilesImportPkg.setStyle(SnakesUi.HexBarButton.Style.SECONDARY);
            btnFilesRemove.setVisibility(View.VISIBLE);
        } else {
            homeReadyStack.setVisibility(View.GONE);
            homeEmptyStack.setVisibility(View.VISIBLE);
            homeStatusLine.setText("Supports N-Gage .ZIP and Symbian S60 .SIS / .SISX");
            btnFilesImportPkg.setStyle(SnakesUi.HexBarButton.Style.PRIMARY);
            btnFilesRemove.setVisibility(st.totalFiles > 0 ? View.VISIBLE : View.GONE);
        }

        if (btnFilesExportSaves != null) {
            btnFilesExportSaves.setEnabled(hasSaves);
        }
        filesEditionText.setText(st.summary);
        filesSaveText.setText("Saves: " + saves);
    }

    private void handleSaveExportSelected(Uri uri) {
        if (uri == null) return;
        setImporting(true);
        clearFeedback();
        ioExec.execute(() -> {
            GameDataManager.ImportResult res = GameDataManager.exportSavesZip(this, uri);
            runOnUiThread(() -> {
                setImporting(false);
                showFeedback(res.ok, res.message);
                refreshStatus();
            });
        });
    }

    private void handleSaveImportSelected(Uri uri) {
        if (uri == null) return;
        setImporting(true);
        clearFeedback();
        ioExec.execute(() -> {
            GameDataManager.ImportResult res = GameDataManager.importSavesZip(this, uri);
            runOnUiThread(() -> {
                setImporting(false);
                showFeedback(res.ok, res.message);
                refreshStatus();
            });
        });
    }

    private void handlePackageSelected(Uri uri) {
        if (uri == null) return;
        setImporting(true);
        clearFeedback();
        ioExec.execute(() -> {
            GameDataManager.ImportResult res = GameDataManager.importPackage(this, uri);
            runOnUiThread(() -> {
                setImporting(false);
                showFeedback(res.ok, res.message);
                refreshStatus();
                if (res.ok) {
                    loadLogoAsync();
                }
            });
        });
    }

    private void handleFolderSelected(Uri treeUri) {
        if (treeUri == null) return;
        setImporting(true);
        clearFeedback();
        ioExec.execute(() -> {
            GameDataManager.ImportResult res = GameDataManager.importFolder(this, treeUri);
            runOnUiThread(() -> {
                setImporting(false);
                showFeedback(res.ok, res.message);
                refreshStatus();
                if (res.ok) {
                    loadLogoAsync();
                }
            });
        });
    }

    private void confirmClearData() {
        Dialog dlg = new Dialog(this);
        dlg.requestWindowFeature(Window.FEATURE_NO_TITLE);
        if (dlg.getWindow() != null) {
            dlg.getWindow().setBackgroundDrawable(new ColorDrawable(Color.TRANSPARENT));
        }

        LinearLayout box = new LinearLayout(this);
        box.setOrientation(LinearLayout.VERTICAL);
        box.setBackground(new SnakesUi.ChamferedPanelDrawable(
                this, Color.argb(246, 7, 8, 24), SnakesUi.PANEL_BORDER, 10f));
        box.setPadding(dp(18), dp(18), dp(18), dp(18));

        TextView title = new TextView(this);
        title.setText("Remove Game Files?");
        title.setGravity(Gravity.CENTER);
        title.setTextColor(SnakesUi.TEXT_WHITE);
        title.setTextSize(17f);
        title.setTypeface(SnakesUi.boldTypeface());
        box.addView(title);

        TextView msg = new TextView(this);
        msg.setText("This removes the imported game assets so you can import another N-Gage or Symbian S60 copy. Your saves and high scores will be kept.");
        msg.setGravity(Gravity.CENTER);
        msg.setTextColor(SnakesUi.TEXT_PERIWINKLE);
        msg.setTextSize(13f);
        msg.setLineSpacing(dp(2.5f), 1f);
        msg.setPadding(0, dp(10), 0, dp(18));
        box.addView(msg);

        SnakesUi.HexBarButton btnRemove = new SnakesUi.HexBarButton(
                this, "Remove Files", SnakesUi.HexBarButton.Style.DANGER);
        btnRemove.setShowRails(false);
        btnRemove.setBarHeightDp(42f);
        btnRemove.setOnClickListener(v -> {
            GameDataManager.clearGameData(this);
            clearFeedback();
            refreshStatus();
            loadLogoAsync();
            dlg.dismiss();
        });
        box.addView(btnRemove, railLp(dp(8)));

        SnakesUi.HexBarButton btnCancel = new SnakesUi.HexBarButton(
                this, "Cancel", SnakesUi.HexBarButton.Style.PRIMARY);
        btnCancel.setShowRails(false);
        btnCancel.setBarHeightDp(42f);
        btnCancel.setOnClickListener(v -> dlg.dismiss());
        box.addView(btnCancel, railLp(0));

        dlg.setContentView(box);
        dlg.show();
        if (dlg.getWindow() != null) {
            int w = Math.min(getResources().getDisplayMetrics().widthPixels - dp(40), dp(400));
            dlg.getWindow().setLayout(w, ViewGroup.LayoutParams.WRAP_CONTENT);
        }
    }

    private void launchGame(boolean finishLauncher) {
        Intent intent = new Intent(this, SnakesGameActivity.class);
        startActivity(intent);
        if (finishLauncher) {
            finish();
        }
    }
}
