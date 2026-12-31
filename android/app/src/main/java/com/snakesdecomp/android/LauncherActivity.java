package com.snakesdecomp.android;

import android.app.AlertDialog;
import android.content.Intent;
import android.graphics.Color;
import android.graphics.Typeface;
import android.graphics.drawable.GradientDrawable;
import android.net.Uri;
import android.os.Bundle;
import android.util.TypedValue;
import android.view.Gravity;
import android.view.View;
import android.view.ViewGroup;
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

import com.google.android.material.button.MaterialButton;
import com.google.android.material.materialswitch.MaterialSwitch;

import java.util.concurrent.ExecutorService;
import java.util.concurrent.Executors;

/**
 * Setup & Launcher activity.
 * - On first run (or when opened from in-game "Manage Files"), guides the user to import their own
 *   N-Gage Snakes (6R45_1) .ZIP archive or folder via Android's Storage Access Framework.
 * - On subsequent launches when verified game files are present, launches Snakes directly.
 */
public final class LauncherActivity extends AppCompatActivity {

    public static final String EXTRA_STAY_IN_SETUP = "com.snakesdecomp.android.STAY_IN_SETUP";

    private final ExecutorService ioExec = Executors.newSingleThreadExecutor();
    private GamePrefs prefs;

    private TextView statusBadge;
    private TextView statusBody;
    private TextView saveInfoView;
    private TextView feedbackView;
    private ProgressBar progressBar;
    private MaterialButton btnPlay;
    private MaterialButton btnImportZip;
    private MaterialButton btnImportFolder;
    private MaterialButton btnClearData;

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
            refreshStatus();
        }
    }

    @Override
    protected void onDestroy() {
        ioExec.shutdownNow();
        super.onDestroy();
    }

    private int dp(int v) {
        return Math.round(TypedValue.applyDimension(
                TypedValue.COMPLEX_UNIT_DIP, v, getResources().getDisplayMetrics()));
    }

    private GradientDrawable roundedBox(int fillColor, int strokeColor, int radiusDp) {
        GradientDrawable gd = new GradientDrawable();
        gd.setColor(fillColor);
        gd.setCornerRadius(dp(radiusDp));
        if (strokeColor != 0) {
            gd.setStroke(dp(1), strokeColor);
        }
        return gd;
    }

    private void buildUi() {
        ScrollView scroll = new ScrollView(this);
        scroll.setBackgroundColor(getColor(R.color.snakes_bg));
        scroll.setFillViewport(true);

        LinearLayout outer = new LinearLayout(this);
        outer.setOrientation(LinearLayout.VERTICAL);
        outer.setGravity(Gravity.CENTER_HORIZONTAL);
        scroll.addView(outer, new ViewGroup.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT));

        // Responsive max-width column so both Portrait and Landscape look balanced
        LinearLayout content = new LinearLayout(this);
        content.setOrientation(LinearLayout.VERTICAL);
        int maxW = Math.min(getResources().getDisplayMetrics().widthPixels, dp(560));
        LinearLayout.LayoutParams contentLp = new LinearLayout.LayoutParams(
                maxW, ViewGroup.LayoutParams.WRAP_CONTENT);
        content.setPadding(dp(20), dp(24), dp(20), dp(28));
        outer.addView(content, contentLp);

        ViewCompat.setOnApplyWindowInsetsListener(outer, (v, insets) -> {
            Insets sys = insets.getInsets(WindowInsetsCompat.Type.systemBars()
                    | WindowInsetsCompat.Type.displayCutout());
            v.setPadding(sys.left, sys.top, sys.right, sys.bottom);
            return insets;
        });

        // Header
        TextView title = new TextView(this);
        title.setText("SNAKES HD");
        title.setTextColor(getColor(R.color.snakes_accent));
        title.setTextSize(30f);
        title.setTypeface(Typeface.DEFAULT_BOLD);
        title.setLetterSpacing(0.06f);
        content.addView(title);

        TextView subtitle = new TextView(this);
        subtitle.setText(R.string.subtitle);
        subtitle.setTextColor(getColor(R.color.snakes_text_muted));
        subtitle.setTextSize(13.5f);
        subtitle.setPadding(0, dp(2), 0, dp(18));
        content.addView(subtitle);

        // Game Files Card
        LinearLayout dataCard = makeCard();
        content.addView(dataCard);

        LinearLayout badgeRow = new LinearLayout(this);
        badgeRow.setOrientation(LinearLayout.HORIZONTAL);
        badgeRow.setGravity(Gravity.CENTER_VERTICAL);
        dataCard.addView(badgeRow);

        TextView dataTitle = new TextView(this);
        dataTitle.setText("Game Files (6R45_1)");
        dataTitle.setTextColor(getColor(R.color.snakes_text));
        dataTitle.setTextSize(16f);
        dataTitle.setTypeface(Typeface.DEFAULT_BOLD);
        LinearLayout.LayoutParams dtLp = new LinearLayout.LayoutParams(
                0, ViewGroup.LayoutParams.WRAP_CONTENT, 1f);
        badgeRow.addView(dataTitle, dtLp);

        statusBadge = new TextView(this);
        statusBadge.setTextSize(11.5f);
        statusBadge.setTypeface(Typeface.DEFAULT_BOLD);
        statusBadge.setPadding(dp(10), dp(4), dp(10), dp(4));
        badgeRow.addView(statusBadge);

        statusBody = new TextView(this);
        statusBody.setTextColor(getColor(R.color.snakes_text_muted));
        statusBody.setTextSize(13.5f);
        statusBody.setLineSpacing(dp(3), 1f);
        statusBody.setPadding(0, dp(10), 0, dp(12));
        dataCard.addView(statusBody);

        progressBar = new ProgressBar(this, null, android.R.attr.progressBarStyleHorizontal);
        progressBar.setIndeterminate(true);
        progressBar.setVisibility(View.GONE);
        LinearLayout.LayoutParams pbLp = new LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT);
        pbLp.bottomMargin = dp(10);
        dataCard.addView(progressBar, pbLp);

        feedbackView = new TextView(this);
        feedbackView.setTextSize(13f);
        feedbackView.setLineSpacing(dp(2), 1f);
        feedbackView.setPadding(dp(12), dp(10), dp(12), dp(10));
        feedbackView.setVisibility(View.GONE);
        LinearLayout.LayoutParams fbLp = new LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT);
        fbLp.bottomMargin = dp(12);
        dataCard.addView(feedbackView, fbLp);

        btnImportZip = new MaterialButton(this);
        btnImportZip.setText("Import N-Gage .ZIP Archive");
        btnImportZip.setAllCaps(false);
        btnImportZip.setCornerRadius(dp(12));
        btnImportZip.setBackgroundColor(getColor(R.color.snakes_surface_alt));
        btnImportZip.setTextColor(getColor(R.color.snakes_text));
        btnImportZip.setOnClickListener(v ->
                zipPicker.launch(new String[] {
                        "application/zip",
                        "application/x-zip-compressed",
                        "application/octet-stream",
                        "*/*"
                }));
        dataCard.addView(btnImportZip, fullWidthLp(dp(8)));

        btnImportFolder = new MaterialButton(this);
        btnImportFolder.setText("Import 6R45_1 Folder");
        btnImportFolder.setAllCaps(false);
        btnImportFolder.setCornerRadius(dp(12));
        btnImportFolder.setBackgroundColor(getColor(R.color.snakes_surface_alt));
        btnImportFolder.setTextColor(getColor(R.color.snakes_cyan));
        btnImportFolder.setOnClickListener(v -> folderPicker.launch(null));
        dataCard.addView(btnImportFolder, fullWidthLp(dp(6)));

        saveInfoView = new TextView(this);
        saveInfoView.setTextColor(getColor(R.color.snakes_text_muted));
        saveInfoView.setTextSize(12f);
        saveInfoView.setPadding(0, dp(6), 0, 0);
        dataCard.addView(saveInfoView);

        // Primary Launch Button
        btnPlay = new MaterialButton(this);
        btnPlay.setText("PLAY SNAKES");
        btnPlay.setTextSize(16f);
        btnPlay.setTypeface(Typeface.DEFAULT_BOLD);
        btnPlay.setCornerRadius(dp(14));
        btnPlay.setBackgroundColor(getColor(R.color.snakes_accent));
        btnPlay.setTextColor(Color.rgb(7, 23, 13));
        btnPlay.setMinimumHeight(dp(54));
        btnPlay.setOnClickListener(v -> launchGame(false));
        LinearLayout.LayoutParams playLp = fullWidthLp(dp(16));
        playLp.topMargin = dp(14);
        content.addView(btnPlay, playLp);

        // Enhancement Options Card
        LinearLayout optCard = makeCard();
        content.addView(optCard);

        TextView optTitle = new TextView(this);
        optTitle.setText("Display & Audio Enhancements");
        optTitle.setTextColor(getColor(R.color.snakes_text));
        optTitle.setTextSize(15.5f);
        optTitle.setTypeface(Typeface.DEFAULT_BOLD);
        optTitle.setPadding(0, 0, 0, dp(6));
        optCard.addView(optTitle);

        addSwitch(optCard, "HD OpenGL ES 3.0 Renderer (MSAA)", prefs.hdRenderer, v -> {
            prefs.hdRenderer = v;
            prefs.save(this);
        });
        addSwitch(optCard, "Widescreen 3D in Landscape", prefs.widescreen, v -> {
            prefs.widescreen = v;
            prefs.save(this);
        });
        addSwitch(optCard, "High-FPS 3D Interpolation", prefs.highFps, v -> {
            prefs.highFps = v;
            prefs.save(this);
        });
        addSwitch(optCard, "GPU Horizon Fog & Toroidal Wrap", prefs.hdFog, v -> {
            prefs.hdFog = v;
            prefs.save(this);
        });
        addSwitch(optCard, "HD FreeType Fonts", prefs.hdFont, v -> {
            prefs.hdFont = v;
            prefs.save(this);
        });
        addSwitch(optCard, "44.1 kHz Stereo Audio Upsampling", prefs.hqAudio, v -> {
            prefs.hqAudio = v;
            prefs.save(this);
        });
        addSwitch(optCard, "Touch Haptic Feedback", prefs.haptics, v -> {
            prefs.haptics = v;
            prefs.save(this);
        });

        TextView tip = new TextView(this);
        tip.setText("Tip: Both Portrait (Nokia-style deck below screen) and Landscape (full widescreen + floating controls) are supported live. Tap SET in-game to tweak options anytime, or connect a Bluetooth/USB gamepad.");
        tip.setTextColor(getColor(R.color.snakes_text_muted));
        tip.setTextSize(12f);
        tip.setLineSpacing(dp(2), 1f);
        tip.setPadding(0, dp(10), 0, dp(4));
        optCard.addView(tip);

        btnClearData = new MaterialButton(this);
        btnClearData.setText("Remove Imported Game Files");
        btnClearData.setAllCaps(false);
        btnClearData.setCornerRadius(dp(12));
        btnClearData.setBackgroundColor(Color.rgb(42, 22, 28));
        btnClearData.setTextColor(getColor(R.color.snakes_error));
        btnClearData.setOnClickListener(v -> confirmClearData());
        LinearLayout.LayoutParams clrLp = fullWidthLp(0);
        clrLp.topMargin = dp(14);
        content.addView(btnClearData, clrLp);

        setContentView(scroll);
    }

    private LinearLayout makeCard() {
        LinearLayout card = new LinearLayout(this);
        card.setOrientation(LinearLayout.VERTICAL);
        card.setBackground(roundedBox(getColor(R.color.snakes_surface), Color.rgb(34, 48, 70), 16));
        card.setPadding(dp(16), dp(16), dp(16), dp(16));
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

    private interface BoolCb {
        void onChanged(boolean value);
    }

    private void addSwitch(LinearLayout parent, String label, boolean initial, BoolCb cb) {
        MaterialSwitch sw = new MaterialSwitch(this);
        sw.setText(label);
        sw.setTextColor(getColor(R.color.snakes_text));
        sw.setTextSize(14f);
        sw.setChecked(initial);
        sw.setOnCheckedChangeListener((b, checked) -> cb.onChanged(checked));
        parent.addView(sw, fullWidthLp(dp(2)));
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
            feedbackView.setBackground(roundedBox(Color.rgb(16, 46, 30), Color.rgb(46, 232, 108), 10));
            feedbackView.setTextColor(Color.rgb(176, 255, 206));
        } else {
            feedbackView.setBackground(roundedBox(Color.rgb(54, 22, 30), Color.rgb(255, 92, 114), 10));
            feedbackView.setTextColor(Color.rgb(255, 206, 214));
        }
    }

    private void refreshStatus() {
        GameDataManager.DataStatus st = GameDataManager.getStatus(this);
        if (st.ready) {
            statusBadge.setText("READY");
            statusBadge.setTextColor(Color.rgb(7, 23, 13));
            statusBadge.setBackground(roundedBox(getColor(R.color.snakes_accent), 0, 20));
            btnPlay.setEnabled(true);
            btnPlay.setAlpha(1.0f);
            btnClearData.setVisibility(View.VISIBLE);
        } else {
            statusBadge.setText("REQUIRED");
            statusBadge.setTextColor(Color.rgb(36, 22, 4));
            statusBadge.setBackground(roundedBox(getColor(R.color.snakes_amber), 0, 20));
            btnPlay.setEnabled(false);
            btnPlay.setAlpha(0.42f);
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
        new AlertDialog.Builder(this)
                .setTitle("Remove Game Files?")
                .setMessage("This removes the imported 6R45_1 game assets so you can import another copy. Your save data (high scores & progress) will be kept.")
                .setNegativeButton("Cancel", null)
                .setPositiveButton("Remove", (d, which) -> {
                    GameDataManager.clearGameData(this);
                    feedbackView.setVisibility(View.GONE);
                    refreshStatus();
                })
                .show();
    }

    private void launchGame(boolean finishLauncher) {
        Intent intent = new Intent(this, SnakesGameActivity.class);
        startActivity(intent);
        if (finishLauncher) {
            finish();
        }
    }
}
