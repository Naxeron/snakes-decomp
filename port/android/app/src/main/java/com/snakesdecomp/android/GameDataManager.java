package com.snakesdecomp.android;

import android.content.Context;
import android.content.res.AssetManager;
import android.net.Uri;

import androidx.documentfile.provider.DocumentFile;

import java.io.BufferedInputStream;
import java.io.ByteArrayOutputStream;
import java.io.File;
import java.io.FileInputStream;
import java.io.FileOutputStream;
import java.io.IOException;
import java.io.InputStream;
import java.io.OutputStream;
import java.util.ArrayList;
import java.util.Collections;
import java.util.List;
import java.util.Locale;
import java.util.zip.ZipEntry;
import java.util.zip.ZipInputStream;
import java.util.zip.ZipOutputStream;

/**
 * Validates and imports user-supplied Snakes game files from:
 *   - N-Gage 6R45_1 .ZIP archives or extracted folders
 *   - Symbian S60 3rd Edition .SIS / .SISX installers (or .ZIPs containing them)
 *   - Symbian S60 1st & 2nd Edition (e.g. Nokia N70) .SIS installers (or .ZIPs containing them)
 */
public final class GameDataManager {

    private static final int MAX_SIS_BYTES = 64 * 1024 * 1024;

    private static final String[] RESOURCE_CANDIDATES = {
            "6r45_1.r01",
            "6r45_1b.r01",
            "6r45_1.rsc",
            "6r45_1b.rsc",
            "6r45.r01",
            "6r45.rsc",
            "6r45_1.r02",
            "6r45_1.r03",
            "6r45_1.r04",
            "6r45_1.r05",
            "6r45_1b.r02",
            "6r45_1b.r03",
            "6r45_1b.r04",
            "6r45_1b.r05"
    };

    public static final class DataStatus {
        public final boolean ready;
        public final int totalFiles;
        public final List<String> missingFiles;
        public final String summary;
        public final String shortLabel;

        public DataStatus(boolean ready, int totalFiles, List<String> missingFiles, String summary, String shortLabel) {
            this.ready = ready;
            this.totalFiles = totalFiles;
            this.missingFiles = missingFiles;
            this.summary = summary;
            this.shortLabel = shortLabel;
        }
    }

    public static final class ImportResult {
        public final boolean ok;
        public final String message;
        public final int importedCount;

        public ImportResult(boolean ok, String message, int importedCount) {
            this.ok = ok;
            this.message = message;
            this.importedCount = importedCount;
        }
    }

    private static final class Validation {
        final boolean ready;
        final int totalFiles;
        final List<String> missing;
        final String editionLabel;

        Validation(boolean ready, int totalFiles, List<String> missing, String editionLabel) {
            this.ready = ready;
            this.totalFiles = totalFiles;
            this.missing = missing;
            this.editionLabel = editionLabel;
        }
    }

    private static final class SisZipCandidate implements Comparable<SisZipCandidate> {
        final String entryName;
        final long size;

        SisZipCandidate(String entryName, long size) {
            this.entryName = entryName;
            this.size = size;
        }

        @Override
        public int compareTo(SisZipCandidate other) {
            return Long.compare(other.size, this.size); // Largest first
        }
    }

    private GameDataManager() {}

    public static File getAppsRoot(Context ctx) {
        return new File(ctx.getFilesDir(), "apps");
    }

    public static File getAppDir(Context ctx) {
        return new File(getAppsRoot(ctx), "6r45_1");
    }

    public static File getAltAppDir(Context ctx) {
        return new File(getAppsRoot(ctx), "6r45");
    }

    public static File getSaveDir(Context ctx) {
        return new File(ctx.getFilesDir(), "saves");
    }

    public static DataStatus getStatus(Context ctx) {
        File appDir = getAppDir(ctx);
        if (!appDir.isDirectory()) {
            return new DataStatus(false, 0, Collections.emptyList(),
                    "No game files imported yet.\nImport a Snakes .ZIP archive, a Symbian .SIS / .SISX installer (N-Gage, S60 2nd / N70, or S60 3rd), or an extracted folder.",
                    "No game files imported");
        }

        Validation v = validateDirectory(appDir);
        if (v.ready) {
            return new DataStatus(true, v.totalFiles, v.missing,
                    v.editionLabel + " (" + v.totalFiles + " files ready)",
                    v.editionLabel + "  \u2022  Ready");
        }

        StringBuilder sb = new StringBuilder("Missing required files: ");
        for (int i = 0; i < v.missing.size(); i++) {
            if (i > 0) sb.append(", ");
            sb.append(v.missing.get(i));
        }
        return new DataStatus(false, v.totalFiles, v.missing, sb.toString(), "Incomplete game files");
    }

    public static boolean hasSaveFiles(Context ctx) {
        File saveDir = getSaveDir(ctx);
        if (!saveDir.isDirectory()) return false;
        File[] files = saveDir.listFiles();
        if (files == null) return false;
        for (File f : files) {
            if (f.isFile() && f.length() > 0 && !f.getName().endsWith(".tmp")) return true;
        }
        return false;
    }

    public static int getSaveCount(Context ctx) {
        File saveDir = getSaveDir(ctx);
        if (!saveDir.isDirectory()) return 0;
        File[] files = saveDir.listFiles();
        if (files == null) return 0;
        int count = 0;
        for (File f : files) {
            if (f.isFile() && f.length() > 0 && !f.getName().endsWith(".tmp")) count++;
        }
        return count;
    }

    public static String getSaveSummary(Context ctx) {
        int count = getSaveCount(ctx);
        return count == 0 ? "No save data yet" : (count + " save file(s) stored in app data");
    }

    /**
     * Compact status string (<= 24 chars) designed to fit cleanly inside Snakes' native 176px menu label.
     */
    public static String getCompactStatusLine(Context ctx) {
        File appDir = getAppDir(ctx);
        String ed = "Snakes";
        if (appDir.isDirectory()) {
            Validation v = validateDirectory(appDir);
            if (v.editionLabel.contains("3rd")) {
                ed = "S60 3rd";
            } else if (v.editionLabel.contains("N-Gage")) {
                ed = "N-Gage";
            } else {
                ed = "Symbian S60";
            }
        }
        int saves = getSaveCount(ctx);
        String saveStr = (saves == 0) ? "No saves" : (saves == 1 ? "1 save" : (saves + " saves"));
        return ed + " - " + saveStr;
    }

    /**
     * Export all save files (sno.bin, sts.bin, etc.) from app-private storage into a portable .ZIP.
     */
    public static ImportResult exportSavesZip(Context ctx, Uri outUri) {
        File saveDir = getSaveDir(ctx);
        File[] files = saveDir.isDirectory() ? saveDir.listFiles() : null;
        List<File> toPack = new ArrayList<>();
        if (files != null) {
            for (File f : files) {
                if (f.isFile() && f.length() > 0 && !f.getName().endsWith(".tmp")) {
                    toPack.add(f);
                }
            }
        }
        if (toPack.isEmpty()) {
            return new ImportResult(false, "No save data found yet. Play a game first before exporting saves.", 0);
        }

        int exported = 0;
        try (OutputStream raw = ctx.getContentResolver().openOutputStream(outUri)) {
            if (raw == null) {
                return new ImportResult(false, "Unable to open destination file for writing.", 0);
            }
            try (ZipOutputStream zos = new ZipOutputStream(raw)) {
                byte[] buf = new byte[16384];
                for (File f : toPack) {
                    ZipEntry ze = new ZipEntry(f.getName().toLowerCase(Locale.ROOT));
                    zos.putNextEntry(ze);
                    try (FileInputStream fis = new FileInputStream(f)) {
                        int n;
                        while ((n = fis.read(buf)) > 0) {
                            zos.write(buf, 0, n);
                        }
                    }
                    zos.closeEntry();
                    exported++;
                }
            }
        } catch (IOException e) {
            return new ImportResult(false, "Failed to export save backup: " + e.getMessage(), 0);
        }
        return new ImportResult(true, "Exported " + exported + " save file(s) to ZIP backup!", exported);
    }

    /**
     * Restore Snakes save files (sno.bin, sts.bin, *.bin) from a .ZIP backup into app-private saves/.
     */
    public static ImportResult importSavesZip(Context ctx, Uri inUri) {
        final int MAX_SAVE_FILE_BYTES = 2 * 1024 * 1024;
        File stageDir = new File(ctx.getCacheDir(), "save_import_" + System.currentTimeMillis());
        stageDir.mkdirs();

        int restored = 0;
        try (InputStream raw = ctx.getContentResolver().openInputStream(inUri)) {
            if (raw == null) {
                deleteRecursive(stageDir);
                return new ImportResult(false, "Unable to open selected save backup.", 0);
            }
            try (ZipInputStream zis = new ZipInputStream(new BufferedInputStream(raw))) {
                ZipEntry entry;
                while ((entry = zis.getNextEntry()) != null) {
                    if (entry.isDirectory()) continue;
                    String norm = normalizeZipPath(entry.getName());
                    if (norm == null) continue;
                    String base = basename(norm).toLowerCase(Locale.ROOT);
                    if (base.isEmpty() || base.contains("/") || base.contains("\\")) continue;
                    if (!"sno.bin".equals(base) && !"sts.bin".equals(base) && !base.endsWith(".bin")) {
                        continue;
                    }
                    byte[] data = readAllBytesCapped(zis, MAX_SAVE_FILE_BYTES);
                    if (data.length == 0) continue;
                    File out = new File(stageDir, base);
                    try (FileOutputStream fos = new FileOutputStream(out)) {
                        fos.write(data);
                    }
                    restored++;
                }
            }
        } catch (IOException e) {
            deleteRecursive(stageDir);
            return new ImportResult(false, "Failed to read save backup ZIP: " + e.getMessage(), 0);
        }

        if (restored == 0) {
            deleteRecursive(stageDir);
            return new ImportResult(false,
                    "No Snakes save files (sno.bin / sts.bin) were found inside this ZIP backup.", 0);
        }

        File saveDir = getSaveDir(ctx);
        saveDir.mkdirs();
        File[] staged = stageDir.listFiles();
        try {
            if (staged != null) {
                for (File f : staged) {
                    if (!f.isFile()) continue;
                    File dst = new File(saveDir, f.getName());
                    try (InputStream in = new FileInputStream(f)) {
                        copyStreamToFile(in, dst);
                    }
                }
            }
        } catch (IOException e) {
            deleteRecursive(stageDir);
            return new ImportResult(false, "Failed to install restored saves: " + e.getMessage(), 0);
        }
        deleteRecursive(stageDir);
        return new ImportResult(true, "Restored " + restored + " save file(s) from backup!", restored);
    }

    public static void clearGameData(Context ctx) {
        deleteRecursive(getAppsRoot(ctx));
    }

    /**
     * Checks whether this APK contains game assets bundled by "Send Game" under
     * {@code assets/bundled_game/6r45_1/}. Always returns false for clean-room releases.
     */
    public static boolean hasBundledAssets(Context ctx) {
        try {
            String[] list = ctx.getAssets().list(ApkBundler.BUNDLED_ASSET_ROOT + "/6r45_1");
            return list != null && list.length > 0;
        } catch (IOException e) {
            return false;
        }
    }

    /**
     * Extracts game assets bundled inside {@code assets/bundled_game/} into app-private storage
     * so APKs shared via "Send Game" launch straight into gameplay with zero manual setup.
     */
    public static ImportResult extractBundledAssets(Context ctx) {
        AssetManager am = ctx.getAssets();
        String mainAssetDir = ApkBundler.BUNDLED_ASSET_ROOT + "/6r45_1";
        String altAssetDir  = ApkBundler.BUNDLED_ASSET_ROOT + "/6r45";

        String[] mainFiles;
        try {
            mainFiles = am.list(mainAssetDir);
        } catch (IOException e) {
            return new ImportResult(false, "Failed to inspect bundled assets: " + e.getMessage(), 0);
        }
        if (mainFiles == null || mainFiles.length == 0) {
            return new ImportResult(false, "No bundled game assets present.", 0);
        }

        File stageRoot = new File(ctx.getCacheDir(), "bundled_stage_" + System.currentTimeMillis());
        File stageMain = new File(stageRoot, "6r45_1");
        File stageAlt  = new File(stageRoot, "6r45");
        stageMain.mkdirs();

        int extracted = 0;
        try {
            for (String name : mainFiles) {
                if (name == null || name.isEmpty() || name.contains("/") || name.contains("\\")) continue;
                String lower = name.toLowerCase(Locale.ROOT);
                if ("sno.bin".equals(lower) || "sts.bin".equals(lower)) continue;
                try (InputStream in = am.open(mainAssetDir + "/" + name)) {
                    copyStreamToFile(in, new File(stageMain, lower));
                    extracted++;
                }
            }
            String[] altFiles = am.list(altAssetDir);
            if (altFiles != null && altFiles.length > 0) {
                stageAlt.mkdirs();
                for (String name : altFiles) {
                    if (name == null || name.isEmpty() || name.contains("/") || name.contains("\\")) continue;
                    String lower = name.toLowerCase(Locale.ROOT);
                    if ("sno.bin".equals(lower) || "sts.bin".equals(lower)) continue;
                    try (InputStream in = am.open(altAssetDir + "/" + name)) {
                        copyStreamToFile(in, new File(stageAlt, lower));
                        extracted++;
                    }
                }
            }
        } catch (IOException e) {
            deleteRecursive(stageRoot);
            return new ImportResult(false, "Failed to unpack bundled game files: " + e.getMessage(), 0);
        }

        return finalizeStagedImport(ctx, stageRoot, stageMain, stageAlt, extracted);
    }

    /**
     * Backward-compatible entry point; accepts .ZIP archives as well as .SIS / .SISX installers.
     */
    public static ImportResult importZip(Context ctx, Uri uri) {
        return importPackage(ctx, uri);
    }

    /**
     * Import game files from any selected .ZIP archive or Symbian .SIS / .SISX installer.
     */
    public static ImportResult importPackage(Context ctx, Uri uri) {
        byte[] hdr = new byte[16];
        int hdrLen = 0;
        try (InputStream raw = ctx.getContentResolver().openInputStream(uri)) {
            if (raw == null) {
                return new ImportResult(false, "Unable to open the selected file.", 0);
            }
            while (hdrLen < hdr.length) {
                int n = raw.read(hdr, hdrLen, hdr.length - hdrLen);
                if (n <= 0) break;
                hdrLen += n;
            }
        } catch (IOException e) {
            return new ImportResult(false, "Failed to read selected file: " + e.getMessage(), 0);
        }

        if (hdrLen >= 4 && hdr[0] == 'P' && hdr[1] == 'K'
                && (hdr[2] == 3 || hdr[2] == 5 || hdr[2] == 7)) {
            return importZipInternal(ctx, uri);
        }

        if (hdrLen >= 12 && SymbianSisExtractor.detectFormat(hdr) != SymbianSisExtractor.Format.UNKNOWN) {
            return importSisUri(ctx, uri);
        }

        return new ImportResult(false,
                "Unsupported file format.\n\n"
                        + "Please choose a Snakes .ZIP archive or a Symbian .SIS / .SISX installer (N-Gage, S60 2nd Edition / N70, or S60 3rd Edition).",
                0);
    }

    private static ImportResult importSisUri(Context ctx, Uri sisUri) {
        byte[] sisBytes;
        try (InputStream raw = ctx.getContentResolver().openInputStream(sisUri)) {
            if (raw == null) {
                return new ImportResult(false, "Unable to open the selected SIS/SISX file.", 0);
            }
            sisBytes = readAllBytesCapped(raw, MAX_SIS_BYTES);
        } catch (IOException e) {
            return new ImportResult(false, "Failed to read SIS/SISX file: " + e.getMessage(), 0);
        }
        return extractSisBytesAndInstall(ctx, sisBytes);
    }

    private static ImportResult extractSisBytesAndInstall(Context ctx, byte[] sisBytes) {
        File stageRoot = new File(ctx.getCacheDir(), "import_stage_" + System.currentTimeMillis());
        File stageMain = new File(stageRoot, "6r45_1");
        File stageAlt  = new File(stageRoot, "6r45");
        stageMain.mkdirs();

        int extracted;
        try {
            extracted = SymbianSisExtractor.extract(sisBytes, stageMain);
        } catch (IOException e) {
            deleteRecursive(stageRoot);
            return new ImportResult(false, "Failed to unpack Symbian SIS/SISX installer: " + e.getMessage(), 0);
        }
        return finalizeStagedImport(ctx, stageRoot, stageMain, stageAlt, extracted);
    }

    private static ImportResult importZipInternal(Context ctx, Uri zipUri) {
        String mainPrefix = null;
        String siblingPrefix = null;
        List<SisZipCandidate> sisCandidates = new ArrayList<>();

        // Pass 1: locate extracted Snakes assets (6r45-zz01.pak/.pakc or 6r45_1.app) or embedded .sis/.sisx
        try (InputStream raw = ctx.getContentResolver().openInputStream(zipUri)) {
            if (raw == null) {
                return new ImportResult(false, "Unable to open the selected archive.", 0);
            }
            try (ZipInputStream zis = new ZipInputStream(new BufferedInputStream(raw))) {
                ZipEntry entry;
                while ((entry = zis.getNextEntry()) != null) {
                    if (entry.isDirectory()) continue;
                    String norm = normalizeZipPath(entry.getName());
                    if (norm == null) continue;
                    String lower = norm.toLowerCase(Locale.ROOT);
                    String base = basename(lower);
                    if ("6r45-zz01.pak".equals(base) || "6r45-zz01.pakc".equals(base)) {
                        mainPrefix = parentPrefix(lower);
                    } else if ("6r45_1.app".equals(base) && mainPrefix == null) {
                        mainPrefix = parentPrefix(lower);
                    } else if (lower.endsWith(".sis") || lower.endsWith(".sisx")) {
                        sisCandidates.add(new SisZipCandidate(entry.getName(), entry.getSize()));
                    }
                }
            }
        } catch (IOException e) {
            return new ImportResult(false, "Failed to read ZIP archive: " + e.getMessage(), 0);
        }

        // If no extracted PAKs were found directly, check for a Symbian .SIS / .SISX inside the ZIP
        if (mainPrefix == null) {
            if (!sisCandidates.isEmpty()) {
                Collections.sort(sisCandidates);
                String lastErr = null;
                for (SisZipCandidate cand : sisCandidates) {
                    byte[] sisBytes = readZipEntryBytes(ctx, zipUri, cand.entryName);
                    if (sisBytes == null || SymbianSisExtractor.detectFormat(sisBytes) == SymbianSisExtractor.Format.UNKNOWN) {
                        continue;
                    }
                    ImportResult res = extractSisBytesAndInstall(ctx, sisBytes);
                    if (res.ok) return res;
                    lastErr = res.message;
                }
                return new ImportResult(false,
                        lastErr != null ? lastErr
                                : "The .SIS/.SISX file inside this ZIP does not contain Snakes game assets (6r45-zz01..05.pak/.pakc).",
                        0);
            }
            return new ImportResult(false,
                    "Could not find Snakes game files (6r45-zz01.pak/.pakc or a Snakes .SIS/.SISX) inside this ZIP archive.",
                    0);
        }

        // Check for optional sibling 6r45/ folder next to 6r45_1/
        if (mainPrefix.endsWith("6r45_1/")) {
            siblingPrefix = mainPrefix.substring(0, mainPrefix.length() - "6r45_1/".length()) + "6r45/";
        }

        File stageRoot = new File(ctx.getCacheDir(), "import_stage_" + System.currentTimeMillis());
        File stageMain = new File(stageRoot, "6r45_1");
        File stageAlt  = new File(stageRoot, "6r45");
        stageMain.mkdirs();

        int extracted = 0;
        // Pass 2: extract matching files into staging dir (lowercased filenames)
        try (InputStream raw = ctx.getContentResolver().openInputStream(zipUri)) {
            if (raw == null) {
                deleteRecursive(stageRoot);
                return new ImportResult(false, "Unable to reopen the selected archive.", 0);
            }
            try (ZipInputStream zis = new ZipInputStream(new BufferedInputStream(raw))) {
                ZipEntry entry;
                while ((entry = zis.getNextEntry()) != null) {
                    if (entry.isDirectory()) continue;
                    String norm = normalizeZipPath(entry.getName());
                    if (norm == null) continue;
                    String lower = norm.toLowerCase(Locale.ROOT);
                    String dir = parentPrefix(lower);
                    String base = basename(lower);
                    if (base.isEmpty() || "sno.bin".equals(base) || "sts.bin".equals(base)) continue;

                    File outFile = null;
                    if (dir.equals(mainPrefix)) {
                        outFile = new File(stageMain, base);
                    } else if (siblingPrefix != null && dir.equals(siblingPrefix)) {
                        stageAlt.mkdirs();
                        outFile = new File(stageAlt, base);
                    }

                    if (outFile != null) {
                        copyStreamToFile(zis, outFile);
                        extracted++;
                    }
                }
            }
        } catch (IOException e) {
            deleteRecursive(stageRoot);
            return new ImportResult(false, "Error extracting ZIP archive: " + e.getMessage(), 0);
        }

        return finalizeStagedImport(ctx, stageRoot, stageMain, stageAlt, extracted);
    }

    /**
     * Import game files from a folder selected with ACTION_OPEN_DOCUMENT_TREE.
     * Supports N-Gage 6R45_1 folders, extracted Symbian S60 folders, or a folder containing a .SIS/.SISX file.
     */
    public static ImportResult importFolder(Context ctx, Uri treeUri) {
        DocumentFile root = DocumentFile.fromTreeUri(ctx, treeUri);
        if (root == null || !root.isDirectory()) {
            return new ImportResult(false, "Could not access the selected folder.", 0);
        }

        DocumentFile[] bestSis = new DocumentFile[] { null };
        DocumentFile mainDir = findDirContainingGameAssets(root, 0, bestSis);
        if (mainDir == null) {
            if (bestSis[0] != null) {
                return importSisUri(ctx, bestSis[0].getUri());
            }
            return new ImportResult(false,
                    "Could not find Snakes game files (6r45-zz01.pak/.pakc or a .SIS/.SISX installer) in the selected folder.",
                    0);
        }

        DocumentFile siblingDir = null;
        DocumentFile parent = mainDir.getParentFile();
        if (parent != null && parent.isDirectory()) {
            for (DocumentFile child : parent.listFiles()) {
                if (child.isDirectory() && child.getName() != null
                        && "6r45".equalsIgnoreCase(child.getName())) {
                    siblingDir = child;
                    break;
                }
            }
        }

        File stageRoot = new File(ctx.getCacheDir(), "import_stage_" + System.currentTimeMillis());
        File stageMain = new File(stageRoot, "6r45_1");
        File stageAlt  = new File(stageRoot, "6r45");
        stageMain.mkdirs();

        int copied = 0;
        try {
            copied += copyDocDirFlat(ctx, mainDir, stageMain);
            if (siblingDir != null) {
                stageAlt.mkdirs();
                copied += copyDocDirFlat(ctx, siblingDir, stageAlt);
            }
        } catch (IOException e) {
            deleteRecursive(stageRoot);
            return new ImportResult(false, "Error copying files from folder: " + e.getMessage(), 0);
        }

        return finalizeStagedImport(ctx, stageRoot, stageMain, stageAlt, copied);
    }

    private static Validation validateDirectory(File dir) {
        File[] files = dir.listFiles();
        int count = 0;
        if (files != null) {
            for (File f : files) {
                if (f.isFile() && f.length() > 0) count++;
            }
        }

        List<String> missing = new ArrayList<>();
        boolean hasPakc = false;
        int foundPaks = 0;
        for (int i = 1; i <= 5; i++) {
            String pakName  = "6r45-zz0" + i + ".pak";
            String pakcName = "6r45-zz0" + i + ".pakc";
            File pak  = findFileCaseInsensitive(dir, pakName);
            File pakc = findFileCaseInsensitive(dir, pakcName);
            boolean okPak  = pak  != null && pak.isFile()  && pak.length()  > 0;
            boolean okPakc = pakc != null && pakc.isFile() && pakc.length() > 0;
            if (okPakc) hasPakc = true;
            if (okPak || okPakc) {
                foundPaks++;
            } else {
                missing.add(pakName + " (or .pakc)");
            }
        }

        File matchedRsc = null;
        for (String cand : RESOURCE_CANDIDATES) {
            File rf = findFileCaseInsensitive(dir, cand);
            if (rf != null && rf.isFile() && rf.length() > 0) {
                matchedRsc = rf;
                break;
            }
        }
        if (matchedRsc == null) {
            missing.add("6r45_1.r01 (or 6r45_1b.r01)");
        }

        File appBin = findFileCaseInsensitive(dir, "6r45_1.app");
        boolean isS60v3 = hasPakc
                || isS60v3CompressedRsc(matchedRsc)
                || findFileCaseInsensitive(dir, "6r45_1.exe") != null
                || findFileCaseInsensitive(dir, "6r45_1b.exe") != null;
        String edition;
        if (isS60v3) {
            edition = "Symbian S60 3rd Edition Snakes";
        } else if (appBin != null && isValidE32App(appBin)) {
            edition = "N-Gage / Symbian S60 Snakes";
        } else {
            edition = "Symbian S60 Snakes";
        }

        return new Validation(missing.isEmpty() && foundPaks == 5, count, missing, edition);
    }

    private static ImportResult finalizeStagedImport(
            Context ctx, File stageRoot, File stageMain, File stageAlt, int count) {
        Validation v = validateDirectory(stageMain);
        if (!v.ready) {
            deleteRecursive(stageRoot);
            if (v.missing.size() >= 6) {
                return new ImportResult(false,
                        "This package does not contain Nokia Snakes (6R45) game files. "
                                + "Expected 6r45-zz01..05.pak/.pakc and 6r45_1.r01/.rsc.", 0);
            }
            return new ImportResult(false,
                    "Incomplete Snakes game files. Missing: " + String.join(", ", v.missing), 0);
        }

        File appsRoot = getAppsRoot(ctx);
        deleteRecursive(appsRoot);
        appsRoot.mkdirs();
        getSaveDir(ctx).mkdirs();

        try {
            moveOrCopyDir(stageMain, getAppDir(ctx));
            if (stageAlt.isDirectory()) {
                moveOrCopyDir(stageAlt, getAltAppDir(ctx));
            }
        } catch (IOException e) {
            deleteRecursive(stageRoot);
            return new ImportResult(false, "Failed to install imported files: " + e.getMessage(), 0);
        }

        deleteRecursive(stageRoot);
        return new ImportResult(true,
                "Imported " + v.editionLabel + " (" + count + " files) successfully!", count);
    }

    private static DocumentFile findDirContainingGameAssets(
            DocumentFile dir, int depth, DocumentFile[] bestSis) {
        if (depth > 5) return null;
        DocumentFile[] children = dir.listFiles();
        List<DocumentFile> subdirs = new ArrayList<>();
        for (DocumentFile child : children) {
            String name = child.getName();
            if (name == null) continue;
            if (child.isFile()) {
                String lower = name.toLowerCase(Locale.ROOT);
                if ("6r45-zz01.pak".equals(lower) || "6r45-zz01.pakc".equals(lower)) {
                    return dir;
                }
                if (lower.endsWith(".sis") || lower.endsWith(".sisx")) {
                    if (bestSis[0] == null || child.length() > bestSis[0].length()) {
                        bestSis[0] = child;
                    }
                }
            } else if (child.isDirectory()) {
                subdirs.add(child);
            }
        }
        for (DocumentFile sub : subdirs) {
            DocumentFile found = findDirContainingGameAssets(sub, depth + 1, bestSis);
            if (found != null) return found;
        }
        return null;
    }

    private static byte[] readZipEntryBytes(Context ctx, Uri zipUri, String targetEntryName) {
        try (InputStream raw = ctx.getContentResolver().openInputStream(zipUri)) {
            if (raw == null) return null;
            try (ZipInputStream zis = new ZipInputStream(new BufferedInputStream(raw))) {
                ZipEntry entry;
                while ((entry = zis.getNextEntry()) != null) {
                    if (!entry.isDirectory() && targetEntryName.equals(entry.getName())) {
                        return readAllBytesCapped(zis, MAX_SIS_BYTES);
                    }
                }
            }
        } catch (IOException ignored) {
        }
        return null;
    }

    private static byte[] readAllBytesCapped(InputStream in, int maxBytes) throws IOException {
        ByteArrayOutputStream baos = new ByteArrayOutputStream(65536);
        byte[] buf = new byte[16384];
        int total = 0;
        int n;
        while ((n = in.read(buf)) > 0) {
            total += n;
            if (total > maxBytes) {
                throw new IOException("Selected package exceeds maximum supported size.");
            }
            baos.write(buf, 0, n);
        }
        return baos.toByteArray();
    }

    private static int copyDocDirFlat(Context ctx, DocumentFile srcDir, File dstDir) throws IOException {
        int copied = 0;
        for (DocumentFile child : srcDir.listFiles()) {
            if (!child.isFile()) continue;
            String name = child.getName();
            if (name == null || name.contains("/") || name.contains("\\") || "..".equals(name)) continue;
            String lower = name.toLowerCase(Locale.ROOT);
            if ("sno.bin".equals(lower) || "sts.bin".equals(lower)) continue;
            File out = new File(dstDir, lower);
            try (InputStream in = ctx.getContentResolver().openInputStream(child.getUri())) {
                if (in != null) {
                    copyStreamToFile(in, out);
                    copied++;
                }
            }
        }
        return copied;
    }

    private static boolean isS60v3CompressedRsc(File rscFile) {
        if (rscFile == null || !rscFile.isFile() || rscFile.length() < 24) return false;
        byte[] hdr = new byte[4];
        try (FileInputStream fis = new FileInputStream(rscFile)) {
            if (fis.read(hdr) < 4) return false;
        } catch (IOException e) {
            return false;
        }
        return readU32LE(hdr, 0) == 0x101F4A6BL;
    }

    private static boolean isValidE32App(File appFile) {
        if (appFile == null || !appFile.isFile() || appFile.length() < 0x100) return false;
        byte[] hdr = new byte[0x70];
        try (FileInputStream fis = new FileInputStream(appFile)) {
            int got = fis.read(hdr);
            if (got < 0x68) return false;
        } catch (IOException e) {
            return false;
        }
        // Symbian E32 signature "EPOC" at offset 0x10
        if (hdr[0x10] != 'E' || hdr[0x11] != 'P' || hdr[0x12] != 'O' || hdr[0x13] != 'C') {
            return false;
        }
        long codeSize = readU32LE(hdr, 0x30);
        long codeOff  = readU32LE(hdr, 0x64);
        return codeSize > 0 && codeOff > 0 && (codeOff + codeSize) <= appFile.length();
    }

    private static long readU32LE(byte[] b, int off) {
        return ((long) (b[off] & 0xFF))
                | (((long) (b[off + 1] & 0xFF)) << 8)
                | (((long) (b[off + 2] & 0xFF)) << 16)
                | (((long) (b[off + 3] & 0xFF)) << 24);
    }

    private static File findFileCaseInsensitive(File dir, String targetLower) {
        File direct = new File(dir, targetLower);
        if (direct.isFile()) return direct;
        File[] list = dir.listFiles();
        if (list == null) return null;
        for (File f : list) {
            if (f.isFile() && f.getName().equalsIgnoreCase(targetLower)) return f;
        }
        return null;
    }

    private static String normalizeZipPath(String raw) {
        if (raw == null) return null;
        String s = raw.replace('\\', '/');
        while (s.startsWith("/")) s = s.substring(1);
        if (s.isEmpty() || s.contains("..")) return null;
        return s;
    }

    private static String parentPrefix(String path) {
        int idx = path.lastIndexOf('/');
        return idx < 0 ? "" : path.substring(0, idx + 1);
    }

    private static String basename(String path) {
        int idx = path.lastIndexOf('/');
        return idx < 0 ? path : path.substring(idx + 1);
    }

    private static void copyStreamToFile(InputStream in, File out) throws IOException {
        try (OutputStream os = new FileOutputStream(out)) {
            byte[] buf = new byte[16384];
            int n;
            while ((n = in.read(buf)) > 0) {
                os.write(buf, 0, n);
            }
        }
    }

    private static void moveOrCopyDir(File src, File dst) throws IOException {
        if (src.renameTo(dst)) return;
        dst.mkdirs();
        File[] files = src.listFiles();
        if (files == null) return;
        for (File f : files) {
            if (!f.isFile()) continue;
            try (InputStream in = new FileInputStream(f)) {
                copyStreamToFile(in, new File(dst, f.getName()));
            }
        }
    }

    private static void deleteRecursive(File f) {
        if (f == null || !f.exists()) return;
        if (f.isDirectory()) {
            File[] children = f.listFiles();
            if (children != null) {
                for (File c : children) deleteRecursive(c);
            }
        }
        f.delete();
    }
}
