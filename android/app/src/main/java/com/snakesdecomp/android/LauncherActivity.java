package com.snakesdecomp.android;

import android.app.Dialog;
import android.content.Intent;
import android.graphics.Color;
import android.graphics.Typeface;
import android.graphics.drawable.ColorDrawable;
import android.net.Uri;
import android.os.Bundle;
import android.view.Gravity;
import android.view.View;
import android.view.ViewGroup;
import android.view.Window;
import android.widget.FrameLayout;
import android.widget.LinearLayout;
import android.widget.ProgressBar;
import android.widget.ScrollView;
import android.widget.TextView;

import androidx.activity.result.ActivityResultLauncher;
import androidx.activity.result.contract.ActivityResultContracts;
import androidx.appcompat.app.AppCompatActivity;
import androidx.core.graphics.Insets;
import androidx.core.view.ViewCompat;
import androidx.core.view.WindowInsetsCompat;

import java.util.concurrent.ExecutorService;
import java.util.concurrent.Executors;

/**
 * Setup & Launcher activity styled after Nokia N-Gage Snakes' dark wireframe + cobalt-indigo
 * pointed-hexagon menu aesthetic.
 * - On first run (or when opened from in-game "Manage Files"), guides the user to import their own
 *   N-Gage Snakes (6R45_1) .ZIP archive or folder via Android's Storage Access Framework.
 * - On subsequent launches when verified game files are present, launches Snakes directly.
 */
public final class LauncherActivity extends AppCompatActivity {

    public static final String EXTRA_STAY_IN_SETUP = "com.snakesdecomp.android.STAY_IN_SETUP";

    private final ExecutorService ioExec = Executors.newSingleThreadExecutor();
    private GamePrefs prefs;

    private SnakesUi.HexBadgeView statusBadge;
    private TextView statusBody;
    private TextView saveInfoView;
    private TextView feedbackView;
    private ProgressBar progressBar;
    private SnakesUi.HexBarButton btnPlay;
    private SnakesUi.HexBarButton btnImportZip;
    private SnakesUi.HexBarButton btnImportFolder;
    private SnakesUi.HexBarButton btnClearData;

    private SnakesUi.ToggleRow swSkipIntro;
    private SnakesUi.ToggleRow swHdRenderer;
    private SnakesUi.ToggleRow swWidescreen;
    private SnakesUi.ToggleRow swHighFps;
    private SnakesUi.ToggleRow swHdFog;
    private SnakesUi.ToggleRow swHdFont;
    private SnakesUi.ToggleRow swHqAudio;
    private SnakesUi.ToggleRow swHaptics;

    private final ActivityResultLauncher<String[]> zipPicker =
            registerForActivityResult(new ActivityResultContracts.OpenDocument(), this::handleZipSelected);

    private final ActivityResultLauncher<Uri> folderPicker =
            registerForActivityResult(new ActivityResultContracts.OpenDocumentTree(), this::handleFolderSelected);

    @Override
    protected void onCreate(Bundle savedInstanceState) {
        super.onCreate(savedInstanceState);
        prefs = GamePrefs.load(this);

        boolean stayInSetup = getIntent() != null
                && getIntent().getBooleanExtra(EXTRA_STAY_IN_SETUP, false);

        // If valid game files are already imported and user launched from home screen, jump right in
        if (!stayInSetup && savedInstanceState == null && GameDataManager.getStatus(this).ready) {
            launchGame(true);
            return;
        }

        buildUi();
        refreshStatus();
    }

    @Override
    protected void onResume() {
        super.onResume();
        if (statusBody != null) {
            prefs = GamePrefs.load(this);
            syncToggleViews();
            refreshStatus();
        }
    }

    @Override
    protected void onDestroy() {
        ioExec.shutdownNow();
        super.onDestroy();
    }

    private int dp(float v) {
        return SnakesUi.dp(this, v);
    }

    private void buildUi() {
        FrameLayout root = new FrameLayout(this);
        root.setBackgroundColor(SnakesUi.BG_BLACK);

        // Animated Snakes 3D perspective wireframe floor & orbital backdrop
        SnakesUi.BackdropView backdrop = new SnakesUi.BackdropView(this);
        root.addView(backdrop, new FrameLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.MATCH_PARENT));

        ScrollView scroll = new ScrollView(this);
        scroll.setBackgroundColor(Color.TRANSPARENT);
        scroll.setFillViewport(true);
        scroll.setVerticalScrollBarEnabled(false);
        root.addView(scroll, new FrameLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.MATCH_PARENT));

        LinearLayout outer = new LinearLayout(this);
        outer.setOrientation(LinearLayout.VERTICAL);
        outer.setGravity(Gravity.CENTER_HORIZONTAL);
        scroll.addView(outer, new ViewGroup.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT));

        ViewCompat.setOnApplyWindowInsetsListener(outer, (v, insets) -> {
            Insets sys = insets.getInsets(WindowInsetsCompat.Type.systemBars()
                    | WindowInsetsCompat.Type.displayCutout());
            v.setPadding(sys.left, sys.top, sys.right, sys.bottom);
            return insets;
        });

        // Full-width Snakes Logo Header (rail extends edge-to-edge)
        SnakesUi.LogoHeaderView logo = new SnakesUi.LogoHeaderView(this);
        LinearLayout.LayoutParams logoLp = new LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT);
        logoLp.topMargin = dp(8);
        logoLp.bottomMargin = dp(4);
        outer.addView(logo, logoLp);

        // Full-bleed Primary PLAY SNAKES Hex-Rail Button (iconic Snakes menu bar!)
        btnPlay = new SnakesUi.HexBarButton(this, "PLAY SNAKES", SnakesUi.HexBarButton.Style.PRIMARY);
        btnPlay.setBarHeightDp(48f);
        btnPlay.setShowRails(true);
        btnPlay.setOnClickListener(v -> launchGame(false));
        LinearLayout.LayoutParams playLp = new LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT);
        playLp.topMargin = dp(6);
        playLp.bottomMargin = dp(10);
        outer.addView(btnPlay, playLp);

        // Responsive max-width column for cards so both Portrait and Landscape stay crisp & balanced
        LinearLayout content = new LinearLayout(this);
        content.setOrientation(LinearLayout.VERTICAL);
        int maxW = Math.min(getResources().getDisplayMetrics().widthPixels, dp(560));
        LinearLayout.LayoutParams contentLp = new LinearLayout.LayoutParams(
                maxW, ViewGroup.LayoutParams.WRAP_CONTENT);
        content.setPadding(dp(16), dp(2), dp(16), dp(28));
        outer.addView(content, contentLp);

        // ---- Game Files Section ----
        content.addView(SnakesUi.makeSectionHeader(this, "GAME FILES"));

        LinearLayout dataCard = makeCard();
        content.addView(dataCard);

        LinearLayout badgeRow = new LinearLayout(this);
        badgeRow.setOrientation(LinearLayout.HORIZONTAL);
        badgeRow.setGravity(Gravity.CENTER_VERTICAL);
        dataCard.addView(badgeRow);

        TextView dataTitle = new TextView(this);
        dataTitle.setText("N-Gage Package (6R45_1)");
        dataTitle.setTextColor(SnakesUi.TEXT_WHITE);
        dataTitle.setTextSize(14.5f);
        dataTitle.setTypeface(Typeface.DEFAULT_BOLD);
        LinearLayout.LayoutParams dtLp = new LinearLayout.LayoutParams(
                0, ViewGroup.LayoutParams.WRAP_CONTENT, 1f);
        badgeRow.addView(dataTitle, dtLp);

        statusBadge = new SnakesUi.HexBadgeView(this);
        badgeRow.addView(statusBadge);

        statusBody = new TextView(this);
        statusBody.setTextColor(SnakesUi.TEXT_MUTED);
        statusBody.setTextSize(13f);
        statusBody.setLineSpacing(dp(2.5f), 1f);
        statusBody.setPadding(0, dp(8), 0, dp(10));
        dataCard.addView(statusBody);

        progressBar = new ProgressBar(this, null, android.R.attr.progressBarStyleHorizontal);
        progressBar.setIndeterminate(true);
        progressBar.setVisibility(View.GONE);
        LinearLayout.LayoutParams pbLp = new LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT);
        pbLp.bottomMargin = dp(8);
        dataCard.addView(progressBar, pbLp);

        feedbackView = new TextView(this);
        feedbackView.setTextSize(12.5f);
        feedbackView.setLineSpacing(dp(2), 1f);
        feedbackView.setPadding(dp(12), dp(8), dp(12), dp(8));
        feedbackView.setVisibility(View.GONE);
        LinearLayout.LayoutParams fbLp = new LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT);
        fbLp.bottomMargin = dp(10);
        dataCard.addView(feedbackView, fbLp);

        btnImportZip = new SnakesUi.HexBarButton(
                this, "Import N-Gage .ZIP Archive", SnakesUi.HexBarButton.Style.SECONDARY);
        btnImportZip.setBarHeightDp(42f);
        btnImportZip.setShowRails(true);
        btnImportZip.setOnClickListener(v ->
                zipPicker.launch(new String[] {
                        "application/zip",
                        "application/x-zip-compressed",
                        "application/octet-stream",
                        "*/*"
                }));
        dataCard.addView(btnImportZip, fullWidthLp(dp(6)));

        btnImportFolder = new SnakesUi.HexBarButton(
                this, "Import 6R45_1 Folder", SnakesUi.HexBarButton.Style.CYAN);
        btnImportFolder.setBarHeightDp(42f);
        btnImportFolder.setShowRails(true);
        btnImportFolder.setOnClickListener(v -> folderPicker.launch(null));
        dataCard.addView(btnImportFolder, fullWidthLp(dp(6)));

        saveInfoView = new TextView(this);
        saveInfoView.setTextColor(SnakesUi.TEXT_PERIWINKLE);
        saveInfoView.setTextSize(11.5f);
        saveInfoView.setPadding(dp(4), dp(4), dp(4), 0);
        dataCard.addView(saveInfoView);

        // ---- Options Section ----
        content.addView(SnakesUi.makeSectionHeader(this, "OPTIONS"));

        LinearLayout optCard = makeCard();
        content.addView(optCard);

        swSkipIntro = new SnakesUi.ToggleRow(this, "Skip Intro Logos",
                "Boot straight to the Snakes menu (~22s faster)", prefs.skipIntro, v -> {
            prefs.skipIntro = v;
            prefs.save(this);
        });
        optCard.addView(swSkipIntro);
        optCard.addView(SnakesUi.makeDivider(this));

        swHdRenderer = new SnakesUi.ToggleRow(this, "HD OpenGL ES 3.0 Renderer",
                "Crisp MSAA 3D polygons vs original 176x208 software", prefs.hdRenderer, v -> {
            prefs.hdRenderer = v;
            prefs.save(this);
        });
        optCard.addView(swHdRenderer);
        optCard.addView(SnakesUi.makeDivider(this));

        swWidescreen = new SnakesUi.ToggleRow(this, "Widescreen 3D in Landscape",
                "Expand horizontal FOV edge-to-edge on rotation", prefs.widescreen, v -> {
            prefs.widescreen = v;
            prefs.save(this);
        });
        optCard.addView(swWidescreen);
        optCard.addView(SnakesUi.makeDivider(this));

        swHighFps = new SnakesUi.ToggleRow(this, "High-FPS 3D Interpolation",
                "Smooth 60/120+ Hz camera, snake, and arena motion", prefs.highFps, v -> {
            prefs.highFps = v;
            prefs.save(this);
        });
        optCard.addView(swHighFps);
        optCard.addView(SnakesUi.makeDivider(this));

        swHdFog = new SnakesUi.ToggleRow(this, "GPU Horizon Fog & Torus Wrap", null, prefs.hdFog, v -> {
            prefs.hdFog = v;
            prefs.save(this);
        });
        optCard.addView(swHdFog);
        optCard.addView(SnakesUi.makeDivider(this));

        swHdFont = new SnakesUi.ToggleRow(this, "HD FreeType Fonts", null, prefs.hdFont, v -> {
            prefs.hdFont = v;
            prefs.save(this);
        });
        optCard.addView(swHdFont);
        optCard.addView(SnakesUi.makeDivider(this));

        swHqAudio = new SnakesUi.ToggleRow(this, "44.1 kHz Stereo Audio", null, prefs.hqAudio, v -> {
            prefs.hqAudio = v;
            prefs.save(this);
        });
        optCard.addView(swHqAudio);
        optCard.addView(SnakesUi.makeDivider(this));

        swHaptics = new SnakesUi.ToggleRow(this, "Touch Haptic Feedback", null, prefs.haptics, v -> {
            prefs.haptics = v;
            prefs.save(this);
        });
        optCard.addView(swHaptics);

        TextView tip = new TextView(this);
        tip.setText("Rotate freely between Portrait (grid deck) and Landscape (widescreen + floating hex controls). Tap SET in-game to tweak options anytime, or pair a Bluetooth/USB gamepad.");
        tip.setTextColor(SnakesUi.TEXT_MUTED);
        tip.setTextSize(11.5f);
        tip.setLineSpacing(dp(2), 1f);
        tip.setPadding(dp(4), dp(10), dp(4), dp(2));
        optCard.addView(tip);

        btnClearData = new SnakesUi.HexBarButton(
                this, "Remove Imported Game Files", SnakesUi.HexBarButton.Style.DANGER);
        btnClearData.setBarHeightDp(40f);
        btnClearData.setShowRails(true);
        btnClearData.setOnClickListener(v -> confirmClearData());
        LinearLayout.LayoutParams clrLp = fullWidthLp(0);
        clrLp.topMargin = dp(12);
        content.addView(btnClearData, clrLp);

        setContentView(root);
    }

    private void syncToggleViews() {
        if (swSkipIntro != null)  swSkipIntro.setChecked(prefs.skipIntro);
        if (swHdRenderer != null) swHdRenderer.setChecked(prefs.hdRenderer);
        if (swWidescreen != null) swWidescreen.setChecked(prefs.widescreen);
        if (swHighFps != null)    swHighFps.setChecked(prefs.highFps);
        if (swHdFog != null)      swHdFog.setChecked(prefs.hdFog);
        if (swHdFont != null)     swHdFont.setChecked(prefs.hdFont);
        if (swHqAudio != null)    swHqAudio.setChecked(prefs.hqAudio);
        if (swHaptics != null)    swHaptics.setChecked(prefs.haptics);
    }

    private LinearLayout makeCard() {
        LinearLayout card = new LinearLayout(this);
        card.setOrientation(LinearLayout.VERTICAL);
        card.setBackground(new SnakesUi.ChamferedPanelDrawable(
                this, SnakesUi.PANEL_FILL, SnakesUi.PANEL_BORDER, SnakesUi.PANEL_TICK, 12f));
        card.setPadding(dp(14), dp(14), dp(14), dp(14));
        LinearLayout.LayoutParams lp = new LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT);
        lp.bottomMargin = dp(6);
        card.setLayoutParams(lp);
        return card;
    }

    private LinearLayout.LayoutParams fullWidthLp(int bottomMarginPx) {
        LinearLayout.LayoutParams lp = new LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT);
        lp.bottomMargin = bottomMarginPx;
        return lp;
    }

    private void setImporting(boolean busy) {
        progressBar.setVisibility(busy ? View.VISIBLE : View.GONE);
        btnImportZip.setEnabled(!busy);
        btnImportFolder.setEnabled(!busy);
        btnClearData.setEnabled(!busy);
        if (busy) {
            btnPlay.setEnabled(false);
        }
    }

    private void showFeedback(boolean ok, String message) {
        feedbackView.setVisibility(View.VISIBLE);
        feedbackView.setText(message);
        if (ok) {
            feedbackView.setBackground(new SnakesUi.ChamferedPanelDrawable(
                    this, Color.argb(220, 10, 40, 26), SnakesUi.ACCENT_GREEN, 0, 8f));
            feedbackView.setTextColor(Color.rgb(186, 255, 214));
        } else {
            feedbackView.setBackground(new SnakesUi.ChamferedPanelDrawable(
                    this, Color.argb(220, 52, 12, 20), SnakesUi.ACCENT_CRIMSON_HI, 0, 8f));
            feedbackView.setTextColor(Color.rgb(255, 196, 204));
        }
    }

    private void refreshStatus() {
        GameDataManager.DataStatus st = GameDataManager.getStatus(this);
        if (st.ready) {
            statusBadge.setBadge("READY", Color.rgb(12, 52, 30), SnakesUi.ACCENT_GREEN, Color.rgb(174, 255, 204));
            btnPlay.setEnabled(true);
            btnClearData.setVisibility(View.VISIBLE);
        } else {
            statusBadge.setBadge("REQUIRED", Color.rgb(58, 36, 8), SnakesUi.ACCENT_AMBER, Color.rgb(255, 222, 152));
            btnPlay.setEnabled(false);
            btnClearData.setVisibility(st.totalFiles > 0 ? View.VISIBLE : View.GONE);
        }
        statusBody.setText(st.summary);
        saveInfoView.setText("Saves: " + GameDataManager.getSaveSummary(this));
    }

    private void handleZipSelected(Uri uri) {
        if (uri == null) return;
        setImporting(true);
        feedbackView.setVisibility(View.GONE);
        ioExec.execute(() -> {
            GameDataManager.ImportResult res = GameDataManager.importZip(this, uri);
            runOnUiThread(() -> {
                setImporting(false);
                showFeedback(res.ok, res.message);
                refreshStatus();
            });
        });
    }

    private void handleFolderSelected(Uri treeUri) {
        if (treeUri == null) return;
        setImporting(true);
        feedbackView.setVisibility(View.GONE);
        ioExec.execute(() -> {
            GameDataManager.ImportResult res = GameDataManager.importFolder(this, treeUri);
            runOnUiThread(() -> {
                setImporting(false);
                showFeedback(res.ok, res.message);
                refreshStatus();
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
                this, Color.argb(246, 7, 7, 28), SnakesUi.ACCENT_CRIMSON_HI, SnakesUi.HEX_GLOW, 14f));
        box.setPadding(dp(18), dp(16), dp(18), dp(16));

        TextView title = new TextView(this);
        title.setText("REMOVE GAME FILES?");
        title.setGravity(Gravity.CENTER);
        title.setTextColor(SnakesUi.TEXT_WHITE);
        title.setTextSize(15.5f);
        title.setTypeface(Typeface.DEFAULT_BOLD);
        title.setLetterSpacing(0.08f);
        box.addView(title);

        TextView msg = new TextView(this);
        msg.setText("This removes the imported 6R45_1 game assets so you can import another copy. Your save data (high scores & progress) will be kept.");
        msg.setTextColor(SnakesUi.TEXT_PERIWINKLE);
        msg.setTextSize(13f);
        msg.setLineSpacing(dp(2.5f), 1f);
        msg.setPadding(0, dp(10), 0, dp(14));
        box.addView(msg);

        SnakesUi.HexBarButton btnRemove = new SnakesUi.HexBarButton(
                this, "Remove Files", SnakesUi.HexBarButton.Style.DANGER);
        btnRemove.setBarHeightDp(40f);
        btnRemove.setShowRails(true);
        btnRemove.setOnClickListener(v -> {
            GameDataManager.clearGameData(this);
            feedbackView.setVisibility(View.GONE);
            refreshStatus();
            dlg.dismiss();
        });
        box.addView(btnRemove, fullWidthLp(dp(8)));

        SnakesUi.HexBarButton btnCancel = new SnakesUi.HexBarButton(
                this, "Cancel", SnakesUi.HexBarButton.Style.SECONDARY);
        btnCancel.setBarHeightDp(40f);
        btnCancel.setShowRails(true);
        btnCancel.setOnClickListener(v -> dlg.dismiss());
        box.addView(btnCancel, fullWidthLp(0));

        dlg.setContentView(box);
        dlg.show();
        if (dlg.getWindow() != null) {
            int w = Math.min(getResources().getDisplayMetrics().widthPixels - dp(40), dp(420));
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
