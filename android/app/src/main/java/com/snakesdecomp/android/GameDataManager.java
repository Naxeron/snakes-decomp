package com.snakesdecomp.android;

import android.content.Context;
import android.net.Uri;

import androidx.documentfile.provider.DocumentFile;

import java.io.BufferedInputStream;
import java.io.File;
import java.io.FileInputStream;
import java.io.FileOutputStream;
import java.io.IOException;
import java.io.InputStream;
import java.io.OutputStream;
import java.util.ArrayList;
import java.util.List;
import java.util.Locale;
import java.util.zip.ZipEntry;
import java.util.zip.ZipInputStream;

/**
 * Validates and imports user-supplied N-Gage Snakes (6R45_1) game files
 * from either a .ZIP archive or a folder selected via Android's Storage Access Framework.
 */
public final class GameDataManager {

    private static final String[] REQUIRED_FILES = {
            "6r45_1.app",
            "6r45-zz01.pak",
            "6r45-zz02.pak",
            "6r45-zz03.pak",
            "6r45-zz04.pak",
            "6r45-zz05.pak",
            "6r45_1.r01"
    };

    public static final class DataStatus {
        public final boolean ready;
        public final int totalFiles;
        public final List<String> missingFiles;
        public final String summary;

        public DataStatus(boolean ready, int totalFiles, List<String> missingFiles, String summary) {
            this.ready = ready;
            this.totalFiles = totalFiles;
            this.missingFiles = missingFiles;
            this.summary = summary;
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
        List<String> missing = new ArrayList<>();
        if (!appDir.isDirectory()) {
            for (String req : REQUIRED_FILES) missing.add(req);
            return new DataStatus(false, 0, missing,
                    "No game files imported yet.\nImport your N-Gage Snakes .zip archive or 6R45_1 folder.");
        }

        File[] files = appDir.listFiles();
        int count = 0;
        if (files != null) {
            for (File f : files) {
                if (f.isFile()) count++;
            }
        }

        for (String req : REQUIRED_FILES) {
            File found = findFileCaseInsensitive(appDir, req);
            if (found == null || !found.isFile() || found.length() == 0) {
                missing.add(req);
            }
        }

        if (missing.isEmpty()) {
            File appBin = findFileCaseInsensitive(appDir, "6r45_1.app");
            if (!isValidE32App(appBin)) {
                return new DataStatus(false, count, missing,
                        "6r45_1.app is present but does not appear to be a valid N-Gage Symbian E32 binary.");
            }
            return new DataStatus(true, count, missing,
                    "Verified N-Gage Snakes data (" + count + " files ready).");
        }

        StringBuilder sb = new StringBuilder("Missing required files: ");
        for (int i = 0; i < missing.size(); i++) {
            if (i > 0) sb.append(", ");
            sb.append(missing.get(i));
        }
        return new DataStatus(false, count, missing, sb.toString());
    }

    public static String getSaveSummary(Context ctx) {
        File saveDir = getSaveDir(ctx);
        if (!saveDir.isDirectory()) return "No save data yet";
        File[] files = saveDir.listFiles();
        if (files == null || files.length == 0) return "No save data yet";
        int count = 0;
        for (File f : files) {
            if (f.isFile() && f.length() > 0) count++;
        }
        return count == 0 ? "No save data yet" : (count + " save file(s) stored in app data");
    }

    public static void clearGameData(Context ctx) {
        deleteRecursive(getAppsRoot(ctx));
    }

    /**
     * Import game files from any .zip archive containing 6r45_1.app (any nesting depth & casing).
     */
    public static ImportResult importZip(Context ctx, Uri zipUri) {
        String mainPrefix = null;
        String siblingPrefix = null;
        boolean sawSis = false;

        // Pass 1: locate 6r45_1.app inside the archive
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
                    if (lower.endsWith(".sis") || lower.endsWith(".sisx")) {
                        sawSis = true;
                    }
                    String base = basename(lower);
                    if ("6r45_1.app".equals(base)) {
                        mainPrefix = parentPrefix(lower);
                    }
                }
            }
        } catch (IOException e) {
            return new ImportResult(false, "Failed to read ZIP archive: " + e.getMessage(), 0);
        }

        if (mainPrefix == null) {
            if (sawSis) {
                return new ImportResult(false,
                        "This archive contains a Symbian .SIS installer (such as the S60 3rd Edition build), not extracted N-Gage files.\n\n"
                                + "Please select an N-Gage Snakes .ZIP containing System/Apps/6R45_1/ (with 6r45_1.app, 6r45-zz01.pak..05.pak, and 6r45_1.r01).",
                        0);
            }
            return new ImportResult(false,
                    "Could not find 6r45_1.app inside this ZIP archive.\n\n"
                            + "Please choose an N-Gage Snakes archive containing the 6R45_1 directory.",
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
                    if (base.isEmpty()) continue;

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
     * Supports selecting 6R45_1 directly or a parent folder (e.g. Snakes / System / Apps).
     */
    public static ImportResult importFolder(Context ctx, Uri treeUri) {
        DocumentFile root = DocumentFile.fromTreeUri(ctx, treeUri);
        if (root == null || !root.isDirectory()) {
            return new ImportResult(false, "Could not access the selected folder.", 0);
        }

        boolean[] sawSis = new boolean[] { false };
        DocumentFile mainDir = findDirContainingApp(root, 0, sawSis);
        if (mainDir == null) {
            if (sawSis[0]) {
                return new ImportResult(false,
                        "This folder contains a Symbian .SIS installer rather than extracted N-Gage files.\n\n"
                                + "Please select the N-Gage 6R45_1 folder (containing 6r45_1.app and 6r45-zz01.pak..05.pak).",
                        0);
            }
            return new ImportResult(false,
                    "Could not find 6r45_1.app in the selected folder (or its subfolders).\n\n"
                            + "Please select the N-Gage 6R45_1 directory or a parent folder containing it.",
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

    private static ImportResult finalizeStagedImport(
            Context ctx, File stageRoot, File stageMain, File stageAlt, int count) {
        List<String> missing = new ArrayList<>();
        for (String req : REQUIRED_FILES) {
            File f = new File(stageMain, req);
            if (!f.isFile() || f.length() == 0) missing.add(req);
        }
        if (!missing.isEmpty()) {
            deleteRecursive(stageRoot);
            return new ImportResult(false,
                    "Incomplete N-Gage Snakes files. Missing: " + String.join(", ", missing), 0);
        }
        File appBin = new File(stageMain, "6r45_1.app");
        if (!isValidE32App(appBin)) {
            deleteRecursive(stageRoot);
            return new ImportResult(false,
                    "6r45_1.app does not have a valid N-Gage Symbian E32 header.", 0);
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
        return new ImportResult(true, "Imported " + count + " N-Gage game files successfully!", count);
    }

    private static DocumentFile findDirContainingApp(DocumentFile dir, int depth, boolean[] sawSis) {
        if (depth > 5) return null;
        DocumentFile[] children = dir.listFiles();
        List<DocumentFile> subdirs = new ArrayList<>();
        for (DocumentFile child : children) {
            String name = child.getName();
            if (name == null) continue;
            if (child.isFile()) {
                String lower = name.toLowerCase(Locale.ROOT);
                if ("6r45_1.app".equals(lower)) {
                    return dir;
                }
                if (lower.endsWith(".sis") || lower.endsWith(".sisx")) {
                    sawSis[0] = true;
                }
            } else if (child.isDirectory()) {
                subdirs.add(child);
            }
        }
        for (DocumentFile sub : subdirs) {
            DocumentFile found = findDirContainingApp(sub, depth + 1, sawSis);
            if (found != null) return found;
        }
        return null;
    }

    private static int copyDocDirFlat(Context ctx, DocumentFile srcDir, File dstDir) throws IOException {
        int copied = 0;
        for (DocumentFile child : srcDir.listFiles()) {
            if (!child.isFile()) continue;
            String name = child.getName();
            if (name == null || name.contains("/") || name.contains("\\") || "..".equals(name)) continue;
            File out = new File(dstDir, name.toLowerCase(Locale.ROOT));
            try (InputStream in = ctx.getContentResolver().openInputStream(child.getUri())) {
                if (in != null) {
                    copyStreamToFile(in, out);
                    copied++;
                }
            }
        }
        return copied;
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
