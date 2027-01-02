package com.snakesdecomp.android;

import android.content.Intent;
import android.graphics.Color;
import android.net.Uri;
import android.os.Bundle;
import android.os.Handler;
import android.os.Looper;
import android.view.Gravity;
import android.view.View;
import android.view.ViewGroup;
import android.widget.FrameLayout;
import android.widget.LinearLayout;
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
 * First-launch clean-room Snakes setup screen:
 *   - Once game files are imported, immediately boots straight into SnakesGameActivity
 *     (all Options, Visuals, Controls, Touch, Game Files & Save Backups live natively in-game).
 *   - Before import (or after removing files in-game), presents a 1:1 Snakes-styled pointed-hexagon
 *     import menu with zero Material cards or generic dialogs.
 */
public final class LauncherActivity extends AppCompatActivity {

    public static final String EXTRA_RELAUNCH_GAME = "com.snakesdecomp.android.RELAUNCH_GAME";
    public static final String EXTRA_SKIP_BUNDLED_EXTRACT = "com.snakesdecomp.android.SKIP_BUNDLED_EXTRACT";

    private final ExecutorService ioExec = Executors.newSingleThreadExecutor();
    private final Handler uiHandler = new Handler(Looper.getMainLooper());

    private TextView statusLabel;
    private TextView saveNoteLabel;
    private SnakesUi.SegmentedProgressView progressBar;
    private SnakesUi.HexBarButton btnImportPkg;
    private SnakesUi.HexBarButton btnImportFolder;
    private SnakesUi.HexBarButton btnExportSaves;

    private final ActivityResultLauncher<String[]> packagePicker =
            registerForActivityResult(new ActivityResultContracts.OpenDocument(), this::handlePackageSelected);

    private final ActivityResultLauncher<Uri> folderPicker =
            registerForActivityResult(new ActivityResultContracts.OpenDocumentTree(), this::handleFolderSelected);

    private final ActivityResultLauncher<String> saveExportPicker =
            registerForActivityResult(new ActivityResultContracts.CreateDocument("application/zip"), this::handleSaveExportSelected);

    @Override
    protected void onCreate(Bundle savedInstanceState) {
        super.onCreate(savedInstanceState);

        boolean relaunch = getIntent() != null
                && getIntent().getBooleanExtra(EXTRA_RELAUNCH_GAME, false);
        boolean skipBundledExtract = getIntent() != null
                && getIntent().getBooleanExtra(EXTRA_SKIP_BUNDLED_EXTRACT, false);

        if (GameDataManager.getStatus(this).ready) {
            // Pitch-black seamless bridge straight into the real game process
            View black = new View(this);
            black.setBackgroundColor(SnakesUi.BG_BLACK);
            setContentView(black);
            if (relaunch) {
                // Brief grace period so the previous :game process finishes exiting cleanly
                uiHandler.postDelayed(() -> {
                    if (!isFinishing() && !isDestroyed()) {
                        launchGameAndFinish();
                    }
                }, 260L);
            } else {
                launchGameAndFinish();
            }
            return;
        }

        // If this APK was shared via "Send Game" with bundled assets, unpack seamlessly on first run
        if (!skipBundledExtract && GameDataManager.hasBundledAssets(this)) {
            View black = new View(this);
            black.setBackgroundColor(SnakesUi.BG_BLACK);
            setContentView(black);
            ioExec.execute(() -> {
                GameDataManager.ImportResult res = GameDataManager.extractBundledAssets(this);
                runOnUiThread(() -> {
                    if (isFinishing() || isDestroyed()) return;
                    if (res.ok) {
                        launchGameAndFinish();
                    } else {
                        buildFirstLaunchUi();
                        refreshStatus();
                        setStatus(SnakesUi.ACCENT_CRIMSON, res.message);
                    }
                });
            });
            return;
        }

        buildFirstLaunchUi();
        refreshStatus();
    }

    @Override
    protected void onDestroy() {
        uiHandler.removeCallbacksAndMessages(null);
        ioExec.shutdownNow();
        super.onDestroy();
    }

    private int dp(float v) {
        return SnakesUi.dp(this, v);
    }

    private void buildFirstLaunchUi() {
        FrameLayout root = new FrameLayout(this);
        root.setBackgroundColor(SnakesUi.BG_BLACK);

        SnakesUi.BackdropView backdropView = new SnakesUi.BackdropView(this);
        root.addView(backdropView, new FrameLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.MATCH_PARENT));

        ScrollView scroll = new ScrollView(this);
        scroll.setBackgroundColor(Color.TRANSPARENT);
        scroll.setFillViewport(true);
        scroll.setVerticalScrollBarEnabled(false);
        root.addView(scroll, new FrameLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.MATCH_PARENT));

        ViewCompat.setOnApplyWindowInsetsListener(scroll, (v, insets) -> {
            Insets sys = insets.getInsets(WindowInsetsCompat.Type.systemBars()
                    | WindowInsetsCompat.Type.displayCutout());
            v.setPadding(sys.left, sys.top, sys.right, sys.bottom);
            return insets;
        });

        LinearLayout col = new LinearLayout(this);
        col.setOrientation(LinearLayout.VERTICAL);
        col.setGravity(Gravity.CENTER);
        col.setPadding(0, dp(24), 0, dp(28));
        scroll.addView(col, new ViewGroup.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT));

        SnakesUi.LogoHeaderView logoHeader = new SnakesUi.LogoHeaderView(this);
        LinearLayout.LayoutParams logoLp = new LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT);
        logoLp.bottomMargin = dp(18);
        col.addView(logoHeader, logoLp);

        // Centered Snakes-style prompt / feedback label (mirrors native CLabelWidget)
        statusLabel = new TextView(this);
        statusLabel.setGravity(Gravity.CENTER);
        statusLabel.setTextColor(SnakesUi.TEXT_SELECTED);
        statusLabel.setTextSize(13.5f);
        statusLabel.setTypeface(SnakesUi.mediumTypeface());
        statusLabel.setLineSpacing(dp(2.5f), 1f);
        statusLabel.setShadowLayer(dp(4), 0f, dp(1), Color.BLACK);
        statusLabel.setPadding(dp(28), 0, dp(28), dp(22));
        col.addView(statusLabel, matchWrap());

        // Authentic 1:1 Snakes full-bleed pointed-hexagon menu bars
        btnImportPkg = makeRailButton(getString(R.string.launcher_btn_import_pkg), SnakesUi.HexBarButton.Style.PRIMARY, 48f);
        btnImportPkg.setOnClickListener(v -> packagePicker.launch(new String[] { "*/*" }));
        col.addView(btnImportPkg, railLp(dp(12)));

        btnImportFolder = makeRailButton(getString(R.string.launcher_btn_import_folder), SnakesUi.HexBarButton.Style.SECONDARY, 46f);
        btnImportFolder.setOnClickListener(v -> folderPicker.launch(null));
        col.addView(btnImportFolder, railLp(dp(12)));

        // Only shown if user previously played & cleared assets to switch editions
        btnExportSaves = makeRailButton(getString(R.string.launcher_btn_export_saves), SnakesUi.HexBarButton.Style.SECONDARY, 44f);
        btnExportSaves.setOnClickListener(v -> saveExportPicker.launch("snakes-saves-backup.zip"));
        btnExportSaves.setVisibility(View.GONE);
        col.addView(btnExportSaves, railLp(dp(12)));

        progressBar = new SnakesUi.SegmentedProgressView(this);
        progressBar.setVisibility(View.GONE);
        LinearLayout.LayoutParams pbLp = matchWrap();
        pbLp.topMargin = dp(10);
        col.addView(progressBar, pbLp);

        saveNoteLabel = new TextView(this);
        saveNoteLabel.setGravity(Gravity.CENTER);
        saveNoteLabel.setTextColor(SnakesUi.TEXT_MUTED);
        saveNoteLabel.setTextSize(12f);
        saveNoteLabel.setTypeface(SnakesUi.mediumTypeface());
        saveNoteLabel.setPadding(dp(24), dp(18), dp(24), 0);
        col.addView(saveNoteLabel, matchWrap());

        setContentView(root);
    }

    private SnakesUi.HexBarButton makeRailButton(String label, SnakesUi.HexBarButton.Style style, float heightDp) {
        SnakesUi.HexBarButton b = new SnakesUi.HexBarButton(this, label, style);
        b.setShowRails(true);
        b.setBarHeightDp(heightDp);
        return b;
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

    private void setImporting(boolean busy, String busyMessage) {
        if (progressBar != null) progressBar.setVisibility(busy ? View.VISIBLE : View.GONE);
        if (btnImportPkg != null) btnImportPkg.setEnabled(!busy);
        if (btnImportFolder != null) btnImportFolder.setEnabled(!busy);
        if (btnExportSaves != null) btnExportSaves.setEnabled(!busy && GameDataManager.hasSaveFiles(this));
        if (busy && statusLabel != null && busyMessage != null) {
            statusLabel.setTextColor(SnakesUi.TEXT_WHITE);
            statusLabel.setText(busyMessage);
        }
    }

    private void setStatus(int color, String msg) {
        if (statusLabel != null) {
            statusLabel.setTextColor(color);
            statusLabel.setText(msg);
        }
    }

    private void refreshStatus() {
        boolean hasSaves = GameDataManager.hasSaveFiles(this);
        if (btnExportSaves != null) {
            btnExportSaves.setVisibility(hasSaves ? View.VISIBLE : View.GONE);
        }
        if (statusLabel != null) {
            statusLabel.setTextColor(SnakesUi.TEXT_SELECTED);
            statusLabel.setText(getString(R.string.launcher_prompt_import));
        }
        if (saveNoteLabel != null) {
            if (hasSaves) {
                saveNoteLabel.setText(getString(R.string.launcher_note_saves_kept, GameDataManager.getSaveCount(this)));
            } else {
                saveNoteLabel.setText(getString(R.string.launcher_note_supported));
            }
        }
    }

    private void handlePackageSelected(Uri uri) {
        if (uri == null) return;
        setImporting(true, getString(R.string.launcher_busy_import_pkg));
        ioExec.execute(() -> {
            GameDataManager.ImportResult res = GameDataManager.importPackage(this, uri);
            runOnUiThread(() -> onImportFinished(res));
        });
    }

    private void handleFolderSelected(Uri treeUri) {
        if (treeUri == null) return;
        setImporting(true, getString(R.string.launcher_busy_import_folder));
        ioExec.execute(() -> {
            GameDataManager.ImportResult res = GameDataManager.importFolder(this, treeUri);
            runOnUiThread(() -> onImportFinished(res));
        });
    }

    private void handleSaveExportSelected(Uri uri) {
        if (uri == null) return;
        setImporting(true, getString(R.string.launcher_busy_export_saves));
        ioExec.execute(() -> {
            GameDataManager.ImportResult res = GameDataManager.exportSavesZip(this, uri);
            runOnUiThread(() -> {
                setImporting(false, null);
                setStatus(res.ok ? SnakesUi.ACCENT_GREEN : SnakesUi.ACCENT_CRIMSON, res.message);
            });
        });
    }

    private void onImportFinished(GameDataManager.ImportResult res) {
        setImporting(false, null);
        if (res.ok) {
            setStatus(SnakesUi.ACCENT_GREEN, getString(R.string.launcher_ready_launching));
            uiHandler.postDelayed(() -> {
                if (!isFinishing() && !isDestroyed()) {
                    launchGameAndFinish();
                }
            }, 220L);
        } else {
            setStatus(SnakesUi.ACCENT_CRIMSON, res.message);
        }
    }

    private void launchGameAndFinish() {
        Intent intent = new Intent(this, SnakesGameActivity.class);
        startActivity(intent);
        finish();
    }
}
