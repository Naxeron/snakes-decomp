package com.snakesdecomp.android;

import android.content.Context;

import java.io.BufferedOutputStream;
import java.io.ByteArrayInputStream;
import java.io.ByteArrayOutputStream;
import java.io.File;
import java.io.FileInputStream;
import java.io.FileOutputStream;
import java.io.IOException;
import java.io.InputStream;
import java.io.OutputStream;
import java.io.RandomAccessFile;
import java.math.BigInteger;
import java.nio.ByteBuffer;
import java.nio.ByteOrder;
import java.nio.charset.StandardCharsets;
import java.security.GeneralSecurityException;
import java.security.KeyFactory;
import java.security.KeyPair;
import java.security.KeyPairGenerator;
import java.security.MessageDigest;
import java.security.PrivateKey;
import java.security.PublicKey;
import java.security.SecureRandom;
import java.security.Signature;
import java.security.cert.CertificateFactory;
import java.security.spec.ECGenParameterSpec;
import java.security.spec.PKCS8EncodedKeySpec;
import java.security.spec.X509EncodedKeySpec;
import java.util.ArrayList;
import java.util.Arrays;
import java.util.Collections;
import java.util.Comparator;
import java.util.LinkedHashMap;
import java.util.List;
import java.util.Locale;
import java.util.Map;
import java.util.zip.CRC32;
import java.util.zip.Deflater;

/**
 * Pure-Java on-device APK bundler & APK Signature Scheme v2 signer for Snakes' "Send Game".
 *
 * Keeps the repository and official releases 100% clean-room: when a user who has already
 * imported their own Snakes game files taps "Send Game", this class reads the app's own
 * installed Universal APK (sourceDir), injects the required game assets from app-private
 * storage under {@code assets/bundled_game/}, preserves strict 16 KB alignment for native
 * {@code .so} libraries and 4-byte alignment for {@code resources.arsc} / STORED entries,
 * and signs the output with a persisted on-device ECDSA P-256 key using APK Signature
 * Scheme v2 (supported on Android 7.0+ / API 24..36).
 */
public final class ApkBundler {

    public static final String BUNDLED_ASSET_ROOT = "bundled_game";
    public static final String BUNDLED_MAIN_PREFIX = "assets/" + BUNDLED_ASSET_ROOT + "/6r45_1/";
    public static final String BUNDLED_ALT_PREFIX  = "assets/" + BUNDLED_ASSET_ROOT + "/6r45/";

    private static final String SHARE_DIR_NAME   = "share";
    private static final String SHARE_APK_NAME   = "SnakesHD.apk";
    private static final String SHARE_STAMP_NAME = "SnakesHD.stamp";
    private static final String KEY_DIR_NAME     = "share_key";
    private static final String KEY_PRIV_NAME    = "ec_p256.pk8";
    private static final String KEY_PUB_NAME     = "ec_p256.spki";
    private static final String KEY_CERT_NAME    = "ec_p256.der";

    // ZIP signatures
    private static final int SIG_LFH  = 0x04034B50;
    private static final int SIG_CDH  = 0x02014B50;
    private static final int SIG_EOCD = 0x06054B50;

    private static final int METHOD_STORED   = 0;
    private static final int METHOD_DEFLATED = 8;

    // APK Signature Scheme v2 constants
    private static final int    APK_SIG_BLOCK_V2_ID = 0x7109871A;
    private static final int    SIG_ALG_ECDSA_SHA256 = 0x0201;
    private static final byte[] APK_SIG_BLOCK_MAGIC =
            "APK Sig Block 42".getBytes(StandardCharsets.US_ASCII);
    private static final int    DIGEST_CHUNK_SIZE = 1024 * 1024; // 1 MiB

    // ASN.1 OIDs for self-signed X.509 v3 certificate
    // 1.2.840.10045.4.3.2 (ecdsa-with-SHA256)
    private static final byte[] OID_ECDSA_WITH_SHA256 = {
            0x06, 0x08, 0x2A, (byte) 0x86, 0x48, (byte) 0xCE, 0x3D, 0x04, 0x03, 0x02
    };
    // 2.5.4.3 (id-at-commonName)
    private static final byte[] OID_COMMON_NAME = {
            0x06, 0x03, 0x55, 0x04, 0x03
    };

    public interface ProgressListener {
        void onProgress(int percent, String status);
    }

    public static final class Messages {
        final String errNoAssets;
        final String stepChecking;
        final String stepCopying;
        final String stepKey;
        final String stepPacking;
        final String stepBundling;
        final String stepSigning;
        final String stepFinalizing;
        final String readyFmt;

        Messages(String errNoAssets, String stepChecking, String stepCopying, String stepKey,
                 String stepPacking, String stepBundling, String stepSigning, String stepFinalizing,
                 String readyFmt) {
            this.errNoAssets = errNoAssets;
            this.stepChecking = stepChecking;
            this.stepCopying = stepCopying;
            this.stepKey = stepKey;
            this.stepPacking = stepPacking;
            this.stepBundling = stepBundling;
            this.stepSigning = stepSigning;
            this.stepFinalizing = stepFinalizing;
            this.readyFmt = readyFmt;
        }

        static final Messages DEFAULT = new Messages(
                "No game assets found",
                "Checking game files...",
                "Copying game APK...",
                "Preparing signing key...",
                "Packing game APK...",
                "Bundling game assets...",
                "Signing APK (v2)...",
                "Finalizing...",
                "Ready (%.1f MB)");

        static Messages fromContext(Context ctx) {
            return new Messages(
                    ctx.getString(R.string.apk_err_no_assets),
                    ctx.getString(R.string.apk_step_checking),
                    ctx.getString(R.string.apk_step_copying),
                    ctx.getString(R.string.apk_step_key),
                    ctx.getString(R.string.apk_step_packing),
                    ctx.getString(R.string.apk_step_bundling),
                    ctx.getString(R.string.apk_step_signing),
                    ctx.getString(R.string.apk_step_finalizing),
                    ctx.getString(R.string.apk_ready_fmt));
        }
    }

    public static final class BundleResult {
        public final boolean ok;
        public final File apkFile;
        public final String message;

        BundleResult(boolean ok, File apkFile, String message) {
            this.ok = ok;
            this.apkFile = apkFile;
            this.message = message;
        }
    }

    private static final class ZipSrcEntry {
        final String name;
        final byte[] nameBytes;
        final int flags;
        final int method;
        final int modTime;
        final int modDate;
        final long crc32;
        final long compressedSize;
        final long uncompressedSize;
        final long localHeaderOffset;

        ZipSrcEntry(String name, byte[] nameBytes, int flags, int method, int modTime, int modDate,
                    long crc32, long compressedSize, long uncompressedSize, long localHeaderOffset) {
            this.name = name;
            this.nameBytes = nameBytes;
            this.flags = flags;
            this.method = method;
            this.modTime = modTime;
            this.modDate = modDate;
            this.crc32 = crc32;
            this.compressedSize = compressedSize;
            this.uncompressedSize = uncompressedSize;
            this.localHeaderOffset = localHeaderOffset;
        }
    }

    private static final class ZipOutEntry {
        final byte[] nameBytes;
        final int flags;
        final int method;
        final int modTime;
        final int modDate;
        final long crc32;
        final long compressedSize;
        final long uncompressedSize;
        final long localHeaderOffset;

        ZipOutEntry(byte[] nameBytes, int flags, int method, int modTime, int modDate,
                    long crc32, long compressedSize, long uncompressedSize, long localHeaderOffset) {
            this.nameBytes = nameBytes;
            this.flags = flags;
            this.method = method;
            this.modTime = modTime;
            this.modDate = modDate;
            this.crc32 = crc32;
            this.compressedSize = compressedSize;
            this.uncompressedSize = uncompressedSize;
            this.localHeaderOffset = localHeaderOffset;
        }
    }

    public static final class SigningIdentity {
        public final PrivateKey privateKey;
        public final PublicKey publicKey;
        public final byte[] certDer;
        public final String fingerprint;

        SigningIdentity(PrivateKey privateKey, PublicKey publicKey, byte[] certDer, String fingerprint) {
            this.privateKey = privateKey;
            this.publicKey = publicKey;
            this.certDer = certDer;
            this.fingerprint = fingerprint;
        }
    }

    private ApkBundler() {}

    /**
     * Builds (or reuses a cached) standalone Snakes HD APK with the user's currently imported
     * game assets bundled inside {@code assets/bundled_game/}, signed with APK Signature Scheme v2.
     */
    public static BundleResult buildStandaloneApk(Context ctx, ProgressListener listener) {
        try {
            File baseApk = new File(ctx.getApplicationInfo().sourceDir);
            if (!baseApk.isFile()) {
                return new BundleResult(false, null, ctx.getString(R.string.apk_err_base_unreadable));
            }
            if (ctx.getApplicationInfo().splitSourceDirs != null
                    && ctx.getApplicationInfo().splitSourceDirs.length > 0) {
                return new BundleResult(false, null, ctx.getString(R.string.apk_err_split_unsupported));
            }

            File mainAppDir = GameDataManager.getAppDir(ctx);
            File altAppDir  = GameDataManager.getAltAppDir(ctx);
            if (!GameDataManager.getStatus(ctx).ready) {
                return new BundleResult(false, null, ctx.getString(R.string.apk_err_no_files));
            }

            File shareDir = new File(ctx.getCacheDir(), SHARE_DIR_NAME);
            shareDir.mkdirs();
            File outApk   = new File(shareDir, SHARE_APK_NAME);
            File stampFile = new File(shareDir, SHARE_STAMP_NAME);
            File keyDir   = new File(ctx.getFilesDir(), KEY_DIR_NAME);

            return buildStandaloneApkCore(
                    baseApk, mainAppDir, altAppDir, keyDir, outApk, stampFile,
                    listener, Messages.fromContext(ctx));
        } catch (Exception e) {
            String msg = e.getMessage();
            if (msg == null || msg.isEmpty()) msg = e.getClass().getSimpleName();
            return new BundleResult(false, null, msg);
        }
    }

    /**
     * Core pure-Java implementation with zero Android Context calls so it can also be tested
     * directly on a desktop JVM against real Android SDK {@code apksigner} and {@code zipalign}.
     */
    public static BundleResult buildStandaloneApkCore(
            File baseApk,
            File mainAppDir,
            File altAppDir,
            File keyDir,
            File outApk,
            File stampFile,
            ProgressListener listener) throws IOException, GeneralSecurityException {
        return buildStandaloneApkCore(
                baseApk, mainAppDir, altAppDir, keyDir, outApk, stampFile,
                listener, Messages.DEFAULT);
    }

    public static BundleResult buildStandaloneApkCore(
            File baseApk,
            File mainAppDir,
            File altAppDir,
            File keyDir,
            File outApk,
            File stampFile,
            ProgressListener listener,
            Messages msgs) throws IOException, GeneralSecurityException {

        final Messages m = (msgs != null) ? msgs : Messages.DEFAULT;
        report(listener, 5, m.stepChecking);

        Map<String, File> assetsToBundle = collectGameAssets(mainAppDir, altAppDir);
        if (assetsToBundle.isEmpty()) {
            return new BundleResult(false, null, m.errNoAssets);
        }

        // Fast-path: if baseApk already bundles the exact same game assets (e.g. a friend
        // re-sending a beamed APK without switching editions), copy baseApk verbatim so its
        // original signature is preserved with zero repacking!
        if (baseApkMatchesBundledAssets(baseApk, assetsToBundle)) {
            String fastStamp = "PREBUNDLED:" + baseApk.length() + ":" + baseApk.lastModified();
            if (outApk.isFile() && outApk.length() > 0 && fastStamp.equals(readStamp(stampFile))) {
                report(listener, 100, formatReadyLabel(outApk, m));
                return new BundleResult(true, outApk, formatReadyLabel(outApk, m));
            }
            report(listener, 45, m.stepCopying);
            File tmpOut = new File(outApk.getParentFile(), outApk.getName() + ".tmp");
            copyFile(baseApk, tmpOut);
            replaceFile(tmpOut, outApk);
            writeStamp(stampFile, fastStamp);
            report(listener, 100, formatReadyLabel(outApk, m));
            return new BundleResult(true, outApk, formatReadyLabel(outApk, m));
        }

        report(listener, 10, m.stepKey);
        SigningIdentity identity = loadOrCreateSigningIdentity(keyDir);

        String stamp = computeCacheStamp(baseApk, assetsToBundle, identity.fingerprint);
        if (outApk.isFile() && outApk.length() > 0 && stamp.equals(readStamp(stampFile))) {
            report(listener, 100, formatReadyLabel(outApk, m));
            return new BundleResult(true, outApk, formatReadyLabel(outApk, m));
        }

        File parentDir = outApk.getParentFile();
        if (parentDir != null) parentDir.mkdirs();
        File unsignedTmp = new File(parentDir, outApk.getName() + ".unsigned.tmp");
        File signedTmp   = new File(parentDir, outApk.getName() + ".signed.tmp");

        try {
            report(listener, 15, m.stepPacking);
            repackAndAlignApk(baseApk, assetsToBundle, unsignedTmp, listener, m);

            report(listener, 82, m.stepSigning);
            signApkV2(unsignedTmp, signedTmp, identity);

            report(listener, 96, m.stepFinalizing);
            replaceFile(signedTmp, outApk);
            writeStamp(stampFile, stamp);
            report(listener, 100, formatReadyLabel(outApk, m));
            return new BundleResult(true, outApk, formatReadyLabel(outApk, m));
        } finally {
            unsignedTmp.delete();
            signedTmp.delete();
        }
    }

    private static String formatReadyLabel(File apk, Messages m) {
        double mb = apk.length() / (1024.0 * 1024.0);
        return String.format(Locale.getDefault(), m.readyFmt, mb);
    }

    private static void report(ProgressListener listener, int pct, String status) {
        if (listener != null) {
            listener.onProgress(pct, status);
        }
    }

    /**
     * Collects only the runtime game assets actually needed by the Snakes port
     * (~650 KB: .pak/.pakc archives, .rXX/.rsc localization tables, .cfg, and .mbm).
     * Skips unused Symbian ARM binaries (.app/.dll) and Symbian SIS templates (.sis/.s__/.aif).
     */
    static Map<String, File> collectGameAssets(File mainAppDir, File altAppDir) {
        Map<String, File> map = new LinkedHashMap<>();
        addRuntimeAssetsFromDir(mainAppDir, BUNDLED_MAIN_PREFIX, map);
        addRuntimeAssetsFromDir(altAppDir, BUNDLED_ALT_PREFIX, map);
        return map;
    }

    private static void addRuntimeAssetsFromDir(File dir, String zipPrefix, Map<String, File> out) {
        if (dir == null || !dir.isDirectory()) return;
        File[] files = dir.listFiles();
        if (files == null) return;
        Arrays.sort(files, Comparator.comparing(f -> f.getName().toLowerCase(Locale.ROOT)));
        for (File f : files) {
            if (!f.isFile() || f.length() <= 0) continue;
            String lower = f.getName().toLowerCase(Locale.ROOT);
            if (!isRuntimeGameAsset(lower)) continue;
            out.put(zipPrefix + lower, f);
        }
    }

    static boolean isRuntimeGameAsset(String lowerName) {
        if (lowerName == null || lowerName.isEmpty()) return false;
        if (lowerName.endsWith(".pak") || lowerName.endsWith(".pakc")) return true;
        if (lowerName.endsWith(".cfg") || lowerName.endsWith(".mbm")) return true;
        if (lowerName.contains("_reg.") || lowerName.contains("_caption.")) return false;
        if (lowerName.endsWith(".rsc")) return true;
        int dot = lowerName.lastIndexOf('.');
        if (dot >= 0 && dot + 4 == lowerName.length()
                && lowerName.charAt(dot + 1) == 'r'
                && lowerName.charAt(dot + 2) == '0') {
            char d = lowerName.charAt(dot + 3);
            return d >= '1' && d <= '5';
        }
        return false;
    }

    private static boolean baseApkMatchesBundledAssets(File baseApk, Map<String, File> expected) {
        try {
            List<ZipSrcEntry> entries = readCentralDirectory(baseApk);
            int bundledCount = 0;
            for (ZipSrcEntry e : entries) {
                if (e.name.startsWith("assets/" + BUNDLED_ASSET_ROOT + "/")) {
                    File local = expected.get(e.name);
                    if (local == null || local.length() != e.uncompressedSize) {
                        return false;
                    }
                    bundledCount++;
                }
            }
            return bundledCount > 0 && bundledCount == expected.size();
        } catch (IOException e) {
            return false;
        }
    }

    private static String computeCacheStamp(File baseApk, Map<String, File> assets, String certFp) {
        StringBuilder sb = new StringBuilder();
        sb.append("V2:").append(baseApk.length()).append(':').append(baseApk.lastModified())
          .append(':').append(certFp);
        for (Map.Entry<String, File> e : assets.entrySet()) {
            File f = e.getValue();
            sb.append('|').append(e.getKey()).append('=')
              .append(f.length()).append(':').append(f.lastModified());
        }
        return sb.toString();
    }

    /* ========================================================================= */
    /*  Fast Raw-Copy ZIP Repacker with 16 KB (.so) & 4-Byte (STORED) Alignment  */
    /* ========================================================================= */

    private static void repackAndAlignApk(
            File baseApk,
            Map<String, File> assetsToBundle,
            File outUnsignedApk,
            ProgressListener listener,
            Messages m) throws IOException {

        List<ZipSrcEntry> srcEntries = readCentralDirectory(baseApk);
        List<ZipSrcEntry> keptEntries = new ArrayList<>(srcEntries.size());
        for (ZipSrcEntry e : srcEntries) {
            if (shouldSkipBaseEntry(e.name)) continue;
            keptEntries.add(e);
        }

        int totalSteps = keptEntries.size() + assetsToBundle.size();
        int doneSteps = 0;
        List<ZipOutEntry> outEntries = new ArrayList<>(totalSteps);
        byte[] ioBuf = new byte[65536];

        try (RandomAccessFile raf = new RandomAccessFile(baseApk, "r");
             OutputStream rawOut = new BufferedOutputStream(new FileOutputStream(outUnsignedApk), 65536)) {

            long offset = 0;

            // 1. Copy base APK entries verbatim (zero re-compression of DEX/resources/libs!)
            for (ZipSrcEntry src : keptEntries) {
                long dataOffset = resolveLocalDataOffset(raf, src.localHeaderOffset);
                int align = requiredAlignment(src.name, src.method);
                int pad = computePadding(offset, src.nameBytes.length, align);
                // Clear bit 3 (data descriptor) since we always write exact CRC & sizes in LFH
                int cleanFlags = src.flags & ~0x0008;

                long entryLfhOffset = offset;
                offset += writeLocalFileHeader(rawOut, src.nameBytes, cleanFlags, src.method,
                        src.modTime, src.modDate, src.crc32,
                        src.compressedSize, src.uncompressedSize, pad);

                raf.seek(dataOffset);
                long remaining = src.compressedSize;
                while (remaining > 0) {
                    int chunk = (int) Math.min(ioBuf.length, remaining);
                    int n = raf.read(ioBuf, 0, chunk);
                    if (n <= 0) throw new IOException("Unexpected EOF reading " + src.name);
                    rawOut.write(ioBuf, 0, n);
                    remaining -= n;
                    offset += n;
                }

                outEntries.add(new ZipOutEntry(src.nameBytes, cleanFlags, src.method,
                        src.modTime, src.modDate, src.crc32,
                        src.compressedSize, src.uncompressedSize, entryLfhOffset));

                doneSteps++;
                if ((doneSteps & 7) == 0 || doneSteps == keptEntries.size()) {
                    int pct = 15 + (doneSteps * 55) / Math.max(1, totalSteps);
                    report(listener, pct, m.stepPacking);
                }
            }

            // 2. Inject locally imported Snakes game assets under assets/bundled_game/
            for (Map.Entry<String, File> asset : assetsToBundle.entrySet()) {
                byte[] nameBytes = asset.getKey().getBytes(StandardCharsets.UTF_8);
                byte[] rawData = readAllBytes(asset.getValue());
                CRC32 crc = new CRC32();
                crc.update(rawData);
                long crcVal = crc.getValue();

                byte[] deflated = deflateRaw(rawData);
                int method;
                byte[] payload;
                if (deflated.length < rawData.length) {
                    method = METHOD_DEFLATED;
                    payload = deflated;
                } else {
                    method = METHOD_STORED;
                    payload = rawData;
                }

                int align = (method == METHOD_STORED) ? 4 : 1;
                int pad = computePadding(offset, nameBytes.length, align);
                long entryLfhOffset = offset;
                offset += writeLocalFileHeader(rawOut, nameBytes, 0, method,
                        0, 0x0021, crcVal, payload.length, rawData.length, pad);
                rawOut.write(payload);
                offset += payload.length;

                outEntries.add(new ZipOutEntry(nameBytes, 0, method,
                        0, 0x0021, crcVal, payload.length, rawData.length, entryLfhOffset));

                doneSteps++;
                int pct = 15 + (doneSteps * 65) / Math.max(1, totalSteps);
                report(listener, pct, m.stepBundling);
            }

            // 3. Write Central Directory
            long cdStart = offset;
            for (ZipOutEntry e : outEntries) {
                offset += writeCentralDirectoryHeader(rawOut, e);
            }
            long cdSize = offset - cdStart;

            // 4. Write End of Central Directory (no ZIP comment)
            writeEocd(rawOut, outEntries.size(), cdSize, cdStart);
            rawOut.flush();
        }
    }

    private static boolean shouldSkipBaseEntry(String name) {
        if (name.startsWith("assets/" + BUNDLED_ASSET_ROOT + "/")) {
            return true;
        }
        if ("stamp-cert-sha256".equals(name)) {
            return true;
        }
        if (name.startsWith("META-INF/")) {
            String rest = name.substring("META-INF/".length());
            if (!rest.contains("/")) {
                String upper = rest.toUpperCase(Locale.ROOT);
                if ("MANIFEST.MF".equals(upper)
                        || upper.endsWith(".SF")
                        || upper.endsWith(".RSA")
                        || upper.endsWith(".DSA")
                        || upper.endsWith(".EC")
                        || upper.startsWith("SIG-")) {
                    return true;
                }
            }
        }
        return false;
    }

    private static int requiredAlignment(String entryName, int method) {
        if (method != METHOD_STORED) return 1;
        // Android 15 requires 16 KB (16384-byte) alignment for uncompressed native .so libraries
        if (entryName.endsWith(".so")) return 16384;
        // Android 11+ requires 4-byte alignment for uncompressed resources.arsc and STORED files
        return 4;
    }

    private static int computePadding(long lfhOffset, int nameLen, int alignment) {
        if (alignment <= 1) return 0;
        long unalignedDataOffset = lfhOffset + 30L + nameLen;
        int rem = (int) (unalignedDataOffset % alignment);
        return (rem == 0) ? 0 : (alignment - rem);
    }

    private static long writeLocalFileHeader(
            OutputStream out, byte[] nameBytes, int flags, int method,
            int modTime, int modDate, long crc32,
            long compSize, long uncompSize, int extraPadLen) throws IOException {
        ByteBuffer bb = ByteBuffer.allocate(30).order(ByteOrder.LITTLE_ENDIAN);
        bb.putInt(SIG_LFH);
        bb.putShort((short) 20); // version needed to extract (2.0)
        bb.putShort((short) flags);
        bb.putShort((short) method);
        bb.putShort((short) modTime);
        bb.putShort((short) modDate);
        bb.putInt((int) crc32);
        bb.putInt((int) compSize);
        bb.putInt((int) uncompSize);
        bb.putShort((short) nameBytes.length);
        bb.putShort((short) extraPadLen);
        out.write(bb.array());
        out.write(nameBytes);
        if (extraPadLen > 0) {
            out.write(new byte[extraPadLen]);
        }
        return 30L + nameBytes.length + extraPadLen;
    }

    private static long writeCentralDirectoryHeader(OutputStream out, ZipOutEntry e) throws IOException {
        ByteBuffer bb = ByteBuffer.allocate(46).order(ByteOrder.LITTLE_ENDIAN);
        bb.putInt(SIG_CDH);
        bb.putShort((short) 20); // version made by
        bb.putShort((short) 20); // version needed
        bb.putShort((short) e.flags);
        bb.putShort((short) e.method);
        bb.putShort((short) e.modTime);
        bb.putShort((short) e.modDate);
        bb.putInt((int) e.crc32);
        bb.putInt((int) e.compressedSize);
        bb.putInt((int) e.uncompressedSize);
        bb.putShort((short) e.nameBytes.length);
        bb.putShort((short) 0); // extra length
        bb.putShort((short) 0); // comment length
        bb.putShort((short) 0); // disk number start
        bb.putShort((short) 0); // internal file attributes
        bb.putInt(0);           // external file attributes
        bb.putInt((int) e.localHeaderOffset);
        out.write(bb.array());
        out.write(e.nameBytes);
        return 46L + e.nameBytes.length;
    }

    private static void writeEocd(OutputStream out, int entryCount, long cdSize, long cdOffset)
            throws IOException {
        ByteBuffer bb = ByteBuffer.allocate(22).order(ByteOrder.LITTLE_ENDIAN);
        bb.putInt(SIG_EOCD);
        bb.putShort((short) 0);
        bb.putShort((short) 0);
        bb.putShort((short) entryCount);
        bb.putShort((short) entryCount);
        bb.putInt((int) cdSize);
        bb.putInt((int) cdOffset);
        bb.putShort((short) 0);
        out.write(bb.array());
    }

    private static List<ZipSrcEntry> readCentralDirectory(File zipFile) throws IOException {
        try (RandomAccessFile raf = new RandomAccessFile(zipFile, "r")) {
            long fileLen = raf.length();
            if (fileLen < 22) throw new IOException("APK too small");

            long eocdOffset = findEocdOffset(raf, fileLen);
            raf.seek(eocdOffset);
            byte[] eocd = new byte[22];
            raf.readFully(eocd);
            ByteBuffer eb = ByteBuffer.wrap(eocd).order(ByteOrder.LITTLE_ENDIAN);
            int totalEntries = eb.getShort(10) & 0xFFFF;
            long cdSize      = eb.getInt(12) & 0xFFFFFFFFL;
            long cdOffset    = eb.getInt(16) & 0xFFFFFFFFL;

            if (cdOffset + cdSize > eocdOffset) {
                throw new IOException("Invalid APK central directory bounds");
            }

            byte[] cdBytes = new byte[(int) cdSize];
            raf.seek(cdOffset);
            raf.readFully(cdBytes);

            List<ZipSrcEntry> list = new ArrayList<>(totalEntries);
            ByteBuffer cb = ByteBuffer.wrap(cdBytes).order(ByteOrder.LITTLE_ENDIAN);
            int pos = 0;
            while (pos + 46 <= cdBytes.length) {
                if (cb.getInt(pos) != SIG_CDH) {
                    throw new IOException("Corrupt central directory entry at " + pos);
                }
                int flags      = cb.getShort(pos + 8) & 0xFFFF;
                int method     = cb.getShort(pos + 10) & 0xFFFF;
                int modTime    = cb.getShort(pos + 12) & 0xFFFF;
                int modDate    = cb.getShort(pos + 14) & 0xFFFF;
                long crc32     = cb.getInt(pos + 16) & 0xFFFFFFFFL;
                long compSz    = cb.getInt(pos + 20) & 0xFFFFFFFFL;
                long uncompSz  = cb.getInt(pos + 24) & 0xFFFFFFFFL;
                int nameLen    = cb.getShort(pos + 28) & 0xFFFF;
                int extraLen   = cb.getShort(pos + 30) & 0xFFFF;
                int commentLen = cb.getShort(pos + 32) & 0xFFFF;
                long lfhOff    = cb.getInt(pos + 42) & 0xFFFFFFFFL;

                byte[] nameBytes = new byte[nameLen];
                System.arraycopy(cdBytes, pos + 46, nameBytes, 0, nameLen);
                String name = new String(nameBytes, StandardCharsets.UTF_8);

                list.add(new ZipSrcEntry(name, nameBytes, flags, method, modTime, modDate,
                        crc32, compSz, uncompSz, lfhOff));
                pos += 46 + nameLen + extraLen + commentLen;
            }
            return list;
        }
    }

    private static long resolveLocalDataOffset(RandomAccessFile raf, long lfhOffset) throws IOException {
        raf.seek(lfhOffset);
        byte[] lfh = new byte[30];
        raf.readFully(lfh);
        ByteBuffer lb = ByteBuffer.wrap(lfh).order(ByteOrder.LITTLE_ENDIAN);
        if (lb.getInt(0) != SIG_LFH) {
            throw new IOException("Invalid local file header at " + lfhOffset);
        }
        int nameLen  = lb.getShort(26) & 0xFFFF;
        int extraLen = lb.getShort(28) & 0xFFFF;
        return lfhOffset + 30L + nameLen + extraLen;
    }

    private static long findEocdOffset(RandomAccessFile raf, long fileLen) throws IOException {
        int maxSearch = (int) Math.min(fileLen, 65535 + 22);
        byte[] tail = new byte[maxSearch];
        long tailStart = fileLen - maxSearch;
        raf.seek(tailStart);
        raf.readFully(tail);
        for (int i = maxSearch - 22; i >= 0; i--) {
            if (tail[i] == 0x50 && tail[i + 1] == 0x4B
                    && tail[i + 2] == 0x05 && tail[i + 3] == 0x06) {
                int commentLen = (tail[i + 20] & 0xFF) | ((tail[i + 21] & 0xFF) << 8);
                if (i + 22 + commentLen == maxSearch) {
                    return tailStart + i;
                }
            }
        }
        throw new IOException("ZIP End of Central Directory not found");
    }

    private static byte[] deflateRaw(byte[] input) {
        Deflater def = new Deflater(Deflater.DEFAULT_COMPRESSION, true);
        try {
            def.setInput(input);
            def.finish();
            ByteArrayOutputStream baos = new ByteArrayOutputStream(Math.max(256, input.length / 2));
            byte[] buf = new byte[16384];
            while (!def.finished()) {
                int n = def.deflate(buf);
                if (n > 0) baos.write(buf, 0, n);
            }
            return baos.toByteArray();
        } finally {
            def.end();
        }
    }

    /* ========================================================================= */
    /*  APK Signature Scheme v2 Signer (Android API 24..36 Compliant)            */
    /* ========================================================================= */

    static void signApkV2(File unsignedApk, File signedApk, SigningIdentity id)
            throws IOException, GeneralSecurityException {
        try (RandomAccessFile raf = new RandomAccessFile(unsignedApk, "r")) {
            long fileLen = raf.length();
            long eocdOffset = findEocdOffset(raf, fileLen);
            int eocdLen = (int) (fileLen - eocdOffset);
            byte[] eocd = new byte[eocdLen];
            raf.seek(eocdOffset);
            raf.readFully(eocd);

            ByteBuffer eb = ByteBuffer.wrap(eocd).order(ByteOrder.LITTLE_ENDIAN);
            long cdSize   = eb.getInt(12) & 0xFFFFFFFFL;
            long cdOffset = eb.getInt(16) & 0xFFFFFFFFL;
            if (cdOffset + cdSize != eocdOffset) {
                throw new IOException("Unexpected gap between Central Directory and EOCD");
            }

            // 1. Compute chunked SHA-256 content digest across sections 1, 3, and 4
            //    (with EOCD cdOffset pointing to the APK Signing Block offset == original cdOffset).
            byte[] contentDigest = computeV2ContentDigest(raf, cdOffset, cdSize, eocd);

            // 2. Build signedData = LP(digests) || LP(certs) || LP(additionalAttributes)
            byte[] digestEntry = concat(u32le(SIG_ALG_ECDSA_SHA256), lp(contentDigest));
            byte[] digestsBlock = lp(digestEntry);
            byte[] certsBlock   = lp(id.certDer);
            byte[] signedData   = concat(lp(digestsBlock), lp(certsBlock), lp(new byte[0]));

            // 3. Sign signedData (raw bytes, excluding outer length prefix) with ECDSA-SHA256
            Signature sig = Signature.getInstance("SHA256withECDSA");
            sig.initSign(id.privateKey);
            sig.update(signedData);
            byte[] sigBytes = sig.sign();

            // 4. Build v2 signer block and outer APK Signing Block
            byte[] sigEntry   = concat(u32le(SIG_ALG_ECDSA_SHA256), lp(sigBytes));
            byte[] sigsBlock  = lp(sigEntry);
            byte[] pubKeyDer  = id.publicKey.getEncoded();
            byte[] signer     = concat(lp(signedData), lp(sigsBlock), lp(pubKeyDer));
            byte[] v2Payload  = lp(lp(signer));

            byte[] apkSigningBlock = buildApkSigningBlock(APK_SIG_BLOCK_V2_ID, v2Payload);

            // 5. Write final signed APK:
            //    [Section 1: 0..cdOffset] + [APK Signing Block] + [Central Dir] + [Patched EOCD]
            long newCdOffset = cdOffset + apkSigningBlock.length;
            byte[] patchedEocd = eocd.clone();
            ByteBuffer.wrap(patchedEocd).order(ByteOrder.LITTLE_ENDIAN).putInt(16, (int) newCdOffset);

            try (OutputStream out = new BufferedOutputStream(new FileOutputStream(signedApk), 65536)) {
                copyRange(raf, 0, cdOffset, out);
                out.write(apkSigningBlock);
                copyRange(raf, cdOffset, cdSize, out);
                out.write(patchedEocd);
                out.flush();
            }
        }
    }

    private static byte[] computeV2ContentDigest(
            RandomAccessFile raf, long sec1Len, long sec3Len, byte[] eocd)
            throws IOException, GeneralSecurityException {

        int chunks1 = chunkCount(sec1Len);
        int chunks3 = chunkCount(sec3Len);
        int chunks4 = chunkCount(eocd.length);
        int totalChunks = chunks1 + chunks3 + chunks4;

        MessageDigest topMd = MessageDigest.getInstance("SHA-256");
        topMd.update((byte) 0x5A);
        topMd.update(u32le(totalChunks));

        MessageDigest chunkMd = MessageDigest.getInstance("SHA-256");
        byte[] buf = new byte[65536];

        digestFileSection(raf, 0, sec1Len, chunkMd, topMd, buf);
        digestFileSection(raf, sec1Len, sec3Len, chunkMd, topMd, buf);
        digestByteArraySection(eocd, chunkMd, topMd);

        return topMd.digest();
    }

    private static int chunkCount(long len) {
        if (len <= 0) return 0;
        return (int) ((len + DIGEST_CHUNK_SIZE - 1L) / DIGEST_CHUNK_SIZE);
    }

    private static void digestFileSection(
            RandomAccessFile raf, long start, long len,
            MessageDigest chunkMd, MessageDigest topMd, byte[] buf) throws IOException {
        raf.seek(start);
        long remaining = len;
        while (remaining > 0) {
            int chunkLen = (int) Math.min(DIGEST_CHUNK_SIZE, remaining);
            chunkMd.reset();
            chunkMd.update((byte) 0xA5);
            chunkMd.update(u32le(chunkLen));
            int leftInChunk = chunkLen;
            while (leftInChunk > 0) {
                int toRead = Math.min(buf.length, leftInChunk);
                int n = raf.read(buf, 0, toRead);
                if (n <= 0) throw new IOException("Unexpected EOF while hashing APK");
                chunkMd.update(buf, 0, n);
                leftInChunk -= n;
            }
            topMd.update(chunkMd.digest());
            remaining -= chunkLen;
        }
    }

    private static void digestByteArraySection(
            byte[] data, MessageDigest chunkMd, MessageDigest topMd) {
        int off = 0;
        int remaining = data.length;
        while (remaining > 0) {
            int chunkLen = Math.min(DIGEST_CHUNK_SIZE, remaining);
            chunkMd.reset();
            chunkMd.update((byte) 0xA5);
            chunkMd.update(u32le(chunkLen));
            chunkMd.update(data, off, chunkLen);
            topMd.update(chunkMd.digest());
            off += chunkLen;
            remaining -= chunkLen;
        }
    }

    private static byte[] buildApkSigningBlock(int blockId, byte[] value) {
        long pairLen = 4L + value.length;
        // sizeOfBlock = [8 + pairLen] + [8 bytes trailing size] + [16 bytes magic]
        long sizeOfBlock = (8L + pairLen) + 8L + 16L;
        int totalBytes = (int) (8L + sizeOfBlock);

        ByteBuffer bb = ByteBuffer.allocate(totalBytes).order(ByteOrder.LITTLE_ENDIAN);
        bb.putLong(sizeOfBlock);
        bb.putLong(pairLen);
        bb.putInt(blockId);
        bb.put(value);
        bb.putLong(sizeOfBlock);
        bb.put(APK_SIG_BLOCK_MAGIC);
        return bb.array();
    }

    /* ========================================================================= */
    /*  Persisted Per-Device ECDSA P-256 Keypair & Self-Signed X.509 v3 Cert     */
    /* ========================================================================= */

    static SigningIdentity loadOrCreateSigningIdentity(File keyDir)
            throws IOException, GeneralSecurityException {
        File privFile = new File(keyDir, KEY_PRIV_NAME);
        File pubFile  = new File(keyDir, KEY_PUB_NAME);
        File certFile = new File(keyDir, KEY_CERT_NAME);

        if (privFile.isFile() && pubFile.isFile() && certFile.isFile()) {
            try {
                byte[] privBytes = readAllBytes(privFile);
                byte[] pubBytes  = readAllBytes(pubFile);
                byte[] certDer   = readAllBytes(certFile);
                KeyFactory kf = KeyFactory.getInstance("EC");
                PrivateKey priv = kf.generatePrivate(new PKCS8EncodedKeySpec(privBytes));
                PublicKey  pub  = kf.generatePublic(new X509EncodedKeySpec(pubBytes));
                validateX509Cert(certDer);
                return new SigningIdentity(priv, pub, certDer, sha256Hex(certDer));
            } catch (Exception ignored) {
                // Regenerate if corrupt
            }
        }

        KeyPairGenerator kpg = KeyPairGenerator.getInstance("EC");
        kpg.initialize(new ECGenParameterSpec("secp256r1"), new SecureRandom());
        KeyPair kp = kpg.generateKeyPair();

        byte[] certDer = generateSelfSignedX509Cert(kp);
        validateX509Cert(certDer);

        keyDir.mkdirs();
        writeAllBytes(privFile, kp.getPrivate().getEncoded());
        writeAllBytes(pubFile,  kp.getPublic().getEncoded());
        writeAllBytes(certFile, certDer);

        return new SigningIdentity(kp.getPrivate(), kp.getPublic(), certDer, sha256Hex(certDer));
    }

    private static void validateX509Cert(byte[] certDer) throws GeneralSecurityException {
        CertificateFactory cf = CertificateFactory.getInstance("X.509");
        cf.generateCertificate(new ByteArrayInputStream(certDer));
    }

    /**
     * Generates a minimal, RFC 5280-compliant DER-encoded X.509 v3 self-signed certificate
     * signed with ECDSA-with-SHA256 using only standard JCA primitives (zero BouncyCastle bloat).
     */
    private static byte[] generateSelfSignedX509Cert(KeyPair kp) throws GeneralSecurityException {
        // [0] EXPLICIT INTEGER 2 (v3)
        byte[] version = derTlv(0xA0, derInteger(BigInteger.valueOf(2)));

        // Positive 64-bit random serial number
        byte[] serialBytes = new byte[8];
        new SecureRandom().nextBytes(serialBytes);
        serialBytes[0] &= 0x7F;
        if (serialBytes[0] == 0) serialBytes[0] = 0x01;
        byte[] serial = derInteger(new BigInteger(1, serialBytes));

        // AlgorithmIdentifier: ecdsa-with-SHA256 (parameters omitted per RFC 5758)
        byte[] sigAlgId = derSequence(OID_ECDSA_WITH_SHA256);

        // Issuer / Subject: CN=Snakes HD Local Share
        byte[] cnAttr = derSequence(OID_COMMON_NAME,
                derTlv(0x0C, "Snakes HD".getBytes(StandardCharsets.UTF_8)));
        byte[] rdn  = derTlv(0x31, cnAttr);
        byte[] name = derSequence(rdn);

        // Validity: 2024-01-01 to 2049-12-31 (UTCTime per RFC 5280 section 4.1.2.5)
        byte[] notBefore = derTlv(0x17, "240101000000Z".getBytes(StandardCharsets.US_ASCII));
        byte[] notAfter  = derTlv(0x17, "491231235959Z".getBytes(StandardCharsets.US_ASCII));
        byte[] validity  = derSequence(notBefore, notAfter);

        // SubjectPublicKeyInfo (already DER-encoded by JCA)
        byte[] spki = kp.getPublic().getEncoded();

        byte[] tbsCert = derSequence(version, serial, sigAlgId, name, validity, name, spki);

        Signature sig = Signature.getInstance("SHA256withECDSA");
        sig.initSign(kp.getPrivate());
        sig.update(tbsCert);
        byte[] sigBytes = sig.sign();

        // BIT STRING: leading 0x00 unused-bits byte + DER signature
        byte[] sigBitStr = new byte[1 + sigBytes.length];
        sigBitStr[0] = 0x00;
        System.arraycopy(sigBytes, 0, sigBitStr, 1, sigBytes.length);

        return derSequence(tbsCert, sigAlgId, derTlv(0x03, sigBitStr));
    }

    private static byte[] derInteger(BigInteger v) {
        return derTlv(0x02, v.toByteArray());
    }

    private static byte[] derSequence(byte[]... items) {
        return derTlv(0x30, concat(items));
    }

    private static byte[] derTlv(int tag, byte[] content) {
        int len = content.length;
        ByteArrayOutputStream baos = new ByteArrayOutputStream(len + 6);
        baos.write(tag);
        if (len < 0x80) {
            baos.write(len);
        } else if (len <= 0xFF) {
            baos.write(0x81);
            baos.write(len);
        } else if (len <= 0xFFFF) {
            baos.write(0x82);
            baos.write((len >> 8) & 0xFF);
            baos.write(len & 0xFF);
        } else {
            baos.write(0x83);
            baos.write((len >> 16) & 0xFF);
            baos.write((len >> 8) & 0xFF);
            baos.write(len & 0xFF);
        }
        baos.write(content, 0, len);
        return baos.toByteArray();
    }

    /* ========================================================================= */
    /*  Low-Level Binary / File Helpers                                          */
    /* ========================================================================= */

    private static byte[] u32le(int v) {
        return new byte[] {
                (byte) (v & 0xFF),
                (byte) ((v >>> 8) & 0xFF),
                (byte) ((v >>> 16) & 0xFF),
                (byte) ((v >>> 24) & 0xFF)
        };
    }

    private static byte[] lp(byte[] data) {
        byte[] out = new byte[4 + data.length];
        byte[] len = u32le(data.length);
        System.arraycopy(len, 0, out, 0, 4);
        System.arraycopy(data, 0, out, 4, data.length);
        return out;
    }

    private static byte[] concat(byte[]... parts) {
        int total = 0;
        for (byte[] p : parts) total += p.length;
        byte[] out = new byte[total];
        int pos = 0;
        for (byte[] p : parts) {
            System.arraycopy(p, 0, out, pos, p.length);
            pos += p.length;
        }
        return out;
    }

    private static void copyRange(RandomAccessFile raf, long start, long len, OutputStream out)
            throws IOException {
        raf.seek(start);
        byte[] buf = new byte[65536];
        long rem = len;
        while (rem > 0) {
            int n = raf.read(buf, 0, (int) Math.min(buf.length, rem));
            if (n <= 0) throw new IOException("Unexpected EOF during APK copy");
            out.write(buf, 0, n);
            rem -= n;
        }
    }

    private static void copyFile(File src, File dst) throws IOException {
        try (InputStream in = new FileInputStream(src);
             OutputStream out = new BufferedOutputStream(new FileOutputStream(dst), 65536)) {
            byte[] buf = new byte[65536];
            int n;
            while ((n = in.read(buf)) > 0) {
                out.write(buf, 0, n);
            }
        }
    }

    private static void replaceFile(File src, File dst) throws IOException {
        if (dst.exists()) dst.delete();
        if (!src.renameTo(dst)) {
            copyFile(src, dst);
            src.delete();
        }
    }

    private static byte[] readAllBytes(File f) throws IOException {
        byte[] out = new byte[(int) f.length()];
        try (FileInputStream fis = new FileInputStream(f)) {
            int off = 0;
            while (off < out.length) {
                int n = fis.read(out, off, out.length - off);
                if (n <= 0) break;
                off += n;
            }
        }
        return out;
    }

    private static void writeAllBytes(File f, byte[] data) throws IOException {
        try (FileOutputStream fos = new FileOutputStream(f)) {
            fos.write(data);
        }
    }

    private static String readStamp(File stampFile) {
        if (stampFile == null || !stampFile.isFile()) return null;
        try {
            return new String(readAllBytes(stampFile), StandardCharsets.UTF_8);
        } catch (IOException e) {
            return null;
        }
    }

    private static void writeStamp(File stampFile, String stamp) {
        if (stampFile == null || stamp == null) return;
        try {
            writeAllBytes(stampFile, stamp.getBytes(StandardCharsets.UTF_8));
        } catch (IOException ignored) {
        }
    }

    private static String sha256Hex(byte[] data) throws GeneralSecurityException {
        byte[] d = MessageDigest.getInstance("SHA-256").digest(data);
        StringBuilder sb = new StringBuilder(d.length * 2);
        for (byte b : d) {
            sb.append(String.format(Locale.US, "%02x", b & 0xFF));
        }
        return sb.toString();
    }
}
