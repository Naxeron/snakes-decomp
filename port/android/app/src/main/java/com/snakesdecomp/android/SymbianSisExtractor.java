package com.snakesdecomp.android;

import java.io.ByteArrayOutputStream;
import java.io.File;
import java.io.FileOutputStream;
import java.io.IOException;
import java.nio.charset.StandardCharsets;
import java.util.ArrayList;
import java.util.List;
import java.util.Locale;
import java.util.zip.DataFormatException;
import java.util.zip.Inflater;

/**
 * Pure-Java extractor for Symbian OS installer packages:
 *   - Symbian OS 9 / S60 3rd Edition (.sis / .sisx, UID1 = 0x10201A7A)
 *   - Symbian OS 6-8 / S60 1st & 2nd Edition / Nokia N70 (.sis, UID3 = 0x10000419)
 *
 * Extracts contained files flat (lowercased basenames) into a target staging directory
 * and recursively unpacks embedded .sis/.sisx sub-packages if present.
 */
public final class SymbianSisExtractor {

    public enum Format {
        UNKNOWN,
        SIS_V9_SISX,
        SIS_V6_SYMBIAN
    }

    private static final long UID1_SISX_V9 = 0x10201A7AL;
    private static final long UID3_SIS_V6  = 0x10000419L;
    private static final int  MAX_RECURSION = 3;
    private static final int  MAX_UNCOMP_FILE = 32 * 1024 * 1024;

    private SymbianSisExtractor() {}

    public static Format detectFormat(byte[] header) {
        if (header == null || header.length < 12) return Format.UNKNOWN;
        long uid1 = u32(header, 0);
        long uid3 = u32(header, 8);
        if (uid1 == UID1_SISX_V9) return Format.SIS_V9_SISX;
        if (uid3 == UID3_SIS_V6)  return Format.SIS_V6_SYMBIAN;
        return Format.UNKNOWN;
    }

    public static int extract(byte[] data, File destDir) throws IOException {
        return extractInternal(data, destDir, 0);
    }

    private static int extractInternal(byte[] data, File destDir, int depth) throws IOException {
        if (depth > MAX_RECURSION) return 0;
        Format fmt = detectFormat(data);
        if (fmt == Format.SIS_V9_SISX) {
            return extractSisV9(data, destDir, depth);
        } else if (fmt == Format.SIS_V6_SYMBIAN) {
            return extractSisV6(data, destDir, depth);
        }
        throw new IOException("Unrecognized Symbian SIS/SISX header.");
    }

    /* =========================================================================
     * Symbian OS 9 / S60 3rd Edition (.sis / .sisx, TLV container)
     * ========================================================================= */

    private static final class SisV9FileDesc {
        final String target;
        final int dataIndex;
        final int fileIndex;
        final int operation;
        final long uncompressedLength;

        SisV9FileDesc(String target, int dataIndex, int fileIndex, int operation, long uncompressedLength) {
            this.target = target;
            this.dataIndex = dataIndex;
            this.fileIndex = fileIndex;
            this.operation = operation;
            this.uncompressedLength = uncompressedLength;
        }
    }

    private static final class Slice {
        final byte[] buf;
        final int off;
        final int len;

        Slice(byte[] buf, int off, int len) {
            this.buf = buf;
            this.off = off;
            this.len = len;
        }
    }

    private static final class TlvLen {
        long len;
        int nextOff;
    }

    private static boolean readTlvLen(byte[] buf, int off, int end, TlvLen out) {
        if (off + 4 > end) return false;
        long lo = u32(buf, off);
        if ((lo & 0x80000000L) != 0) {
            if (off + 8 > end) return false;
            long hi = u32(buf, off + 4);
            out.len = (hi << 32) | (lo & 0x7FFFFFFFL);
            out.nextOff = off + 8;
        } else {
            out.len = lo;
            out.nextOff = off + 4;
        }
        return out.len >= 0 && out.nextOff + out.len <= end;
    }

    private static int pad4(long len) {
        return (int) ((4L - (len & 3L)) & 3L);
    }

    private static int extractSisV9(byte[] data, File destDir, int depth) throws IOException {
        if (data.length < 24) {
            throw new IOException("Truncated Symbian 9 SISX package.");
        }
        List<SisV9FileDesc> descs = new ArrayList<>();
        List<List<Slice>> dataUnits = new ArrayList<>();

        // Top-level TLV starting at offset 16 (typically Contents = 12)
        TlvLen tl = new TlvLen();
        int off = 16;
        while (off + 8 <= data.length) {
            int type = (int) u32(data, off);
            if (!readTlvLen(data, off + 4, data.length, tl)) break;
            int p = tl.nextOff;
            int e = p + (int) tl.len;
            if (type == 12) { // SISContents
                parseV9Contents(data, p, e, descs, dataUnits);
            } else if (type == 13) { // Bare SISController
                parseV9Controller(data, p, e, descs);
            } else if (type == 30) { // Bare SISData
                parseV9Data(data, p, e, dataUnits);
            }
            off = e + pad4(tl.len);
        }

        if (descs.isEmpty() || dataUnits.isEmpty()) {
            throw new IOException("No installable files found in Symbian 9 SIS/SISX package.");
        }

        if (!destDir.isDirectory() && !destDir.mkdirs()) {
            throw new IOException("Failed to create staging directory.");
        }

        int extracted = 0;
        for (SisV9FileDesc fd : descs) {
            // Symbian 9 TSISFileOperation: 1=EOpInstall, 2=EOpRun, 4=EOpText, 8=EOpNull (delete-on-uninstall)
            if ((fd.operation != 1 && fd.operation != 2) || fd.uncompressedLength <= 0) continue;
            if (fd.dataIndex < 0 || fd.dataIndex >= dataUnits.size()) continue;
            List<Slice> unit = dataUnits.get(fd.dataIndex);
            if (fd.fileIndex < 0 || fd.fileIndex >= unit.size()) continue;

            byte[] fileBytes = decodeV9FileData(unit.get(fd.fileIndex));
            if (fileBytes == null || fileBytes.length == 0) continue;

            String base = cleanBasename(fd.target);
            if (base == null || base.isEmpty()) continue;
            if ("sno.bin".equals(base) || "sts.bin".equals(base)) continue;

            if ((base.endsWith(".sis") || base.endsWith(".sisx"))
                    && detectFormat(fileBytes) != Format.UNKNOWN) {
                extracted += extractInternal(fileBytes, destDir, depth + 1);
                continue;
            }

            writeBytes(new File(destDir, base), fileBytes);
            extracted++;
        }
        return extracted;
    }

    private static void parseV9Contents(
            byte[] buf, int start, int end,
            List<SisV9FileDesc> descs, List<List<Slice>> dataUnits) throws IOException {
        TlvLen tl = new TlvLen();
        int off = start;
        while (off + 8 <= end) {
            int type = (int) u32(buf, off);
            if (!readTlvLen(buf, off + 4, end, tl)) break;
            int p = tl.nextOff;
            int e = p + (int) tl.len;
            if (type == 3) { // SISCompressed (commonly wraps SISController)
                byte[] uncomp = decodeV9Compressed(buf, p, e);
                if (uncomp != null && uncomp.length >= 8) {
                    TlvLen ctl = new TlvLen();
                    int ctype = (int) u32(uncomp, 0);
                    if (ctype == 13 && readTlvLen(uncomp, 4, uncomp.length, ctl)) {
                        parseV9Controller(uncomp, ctl.nextOff, ctl.nextOff + (int) ctl.len, descs);
                    }
                }
            } else if (type == 13) { // Uncompressed SISController
                parseV9Controller(buf, p, e, descs);
            } else if (type == 30) { // SISData
                parseV9Data(buf, p, e, dataUnits);
            }
            off = e + pad4(tl.len);
        }
    }

    private static void parseV9Controller(
            byte[] buf, int start, int end, List<SisV9FileDesc> descs) {
        // First scan for DataIndex (type 40) in this controller
        int dataIndex = 0;
        TlvLen tl = new TlvLen();
        int off = start;
        while (off + 8 <= end) {
            int type = (int) u32(buf, off);
            if (!readTlvLen(buf, off + 4, end, tl)) break;
            int p = tl.nextOff;
            int e = p + (int) tl.len;
            if (type == 40 && tl.len >= 4) {
                dataIndex = (int) u32(buf, p);
            }
            off = e + pad4(tl.len);
        }

        // Second pass: walk InstallBlock (28)
        off = start;
        while (off + 8 <= end) {
            int type = (int) u32(buf, off);
            if (!readTlvLen(buf, off + 4, end, tl)) break;
            int p = tl.nextOff;
            int e = p + (int) tl.len;
            if (type == 28) {
                parseV9InstallBlock(buf, p, e, dataIndex, descs);
            }
            off = e + pad4(tl.len);
        }
    }

    private static void parseV9InstallBlock(
            byte[] buf, int start, int end, int dataIndex, List<SisV9FileDesc> descs) {
        TlvLen tl = new TlvLen();
        int off = start;
        while (off + 8 <= end) {
            int type = (int) u32(buf, off);
            if (!readTlvLen(buf, off + 4, end, tl)) break;
            int p = tl.nextOff;
            int e = p + (int) tl.len;
            if (type == 2 && p + 4 <= e) { // SISArray
                int elemType = (int) u32(buf, p);
                int ao = p + 4;
                TlvLen al = new TlvLen();
                while (ao + 4 <= e) {
                    if (!readTlvLen(buf, ao, e, al)) break;
                    int ap = al.nextOff;
                    int ae = ap + (int) al.len;
                    if (elemType == 24) { // SISFileDescription
                        SisV9FileDesc fd = parseV9FileDesc(buf, ap, ae, dataIndex);
                        if (fd != null) descs.add(fd);
                    } else if (elemType == 13) { // Embedded SISController
                        parseV9Controller(buf, ap, ae, descs);
                    } else if (elemType == 26 || elemType == 27) { // SISIf / SISElseIf
                        parseV9Conditional(buf, ap, ae, dataIndex, descs);
                    }
                    ao = ae + pad4(al.len);
                }
            }
            off = e + pad4(tl.len);
        }
    }

    private static void parseV9Conditional(
            byte[] buf, int start, int end, int dataIndex, List<SisV9FileDesc> descs) {
        TlvLen tl = new TlvLen();
        int off = start;
        while (off + 8 <= end) {
            int type = (int) u32(buf, off);
            if (!readTlvLen(buf, off + 4, end, tl)) break;
            int p = tl.nextOff;
            int e = p + (int) tl.len;
            if (type == 28) {
                parseV9InstallBlock(buf, p, e, dataIndex, descs);
            } else if (type == 2 && p + 4 <= e) {
                int elemType = (int) u32(buf, p);
                if (elemType == 27) { // Array of ElseIf
                    int ao = p + 4;
                    TlvLen al = new TlvLen();
                    while (ao + 4 <= e) {
                        if (!readTlvLen(buf, ao, e, al)) break;
                        int ap = al.nextOff;
                        int ae = ap + (int) al.len;
                        parseV9Conditional(buf, ap, ae, dataIndex, descs);
                        ao = ae + pad4(al.len);
                    }
                }
            }
            off = e + pad4(tl.len);
        }
    }

    private static SisV9FileDesc parseV9FileDesc(byte[] buf, int start, int end, int dataIndex) {
        if (end - start < 36) return null;
        int st = (int) u32(buf, start);
        if (st != 1) return null; // First field must be SISString (target path)
        TlvLen sl = new TlvLen();
        if (!readTlvLen(buf, start + 4, end, sl)) return null;
        String target = new String(buf, sl.nextOff, (int) sl.len, StandardCharsets.UTF_16LE);

        // Trailing 28 bytes: operation(4), operationOptions(4), length(8), uncompressedLength(8), fileIndex(4)
        int tail = end - 28;
        if (tail < sl.nextOff + (int) sl.len) return null;
        int op = (int) u32(buf, tail);
        long uncompLo = u32(buf, tail + 16);
        long uncompHi = u32(buf, tail + 20);
        long uncompLen = (uncompHi << 32) | uncompLo;
        int fileIndex = (int) u32(buf, tail + 24);
        return new SisV9FileDesc(target, dataIndex, fileIndex, op, uncompLen);
    }

    private static void parseV9Data(byte[] buf, int start, int end, List<List<Slice>> dataUnits) {
        TlvLen tl = new TlvLen();
        int off = start;
        while (off + 8 <= end) {
            int type = (int) u32(buf, off);
            if (!readTlvLen(buf, off + 4, end, tl)) break;
            int p = tl.nextOff;
            int e = p + (int) tl.len;
            if (type == 2 && p + 4 <= e && u32(buf, p) == 31) { // Array of SISDataUnit
                int ao = p + 4;
                TlvLen dul = new TlvLen();
                while (ao + 4 <= e) {
                    if (!readTlvLen(buf, ao, e, dul)) break;
                    int dp = dul.nextOff;
                    int de = dp + (int) dul.len;
                    dataUnits.add(parseV9DataUnit(buf, dp, de));
                    ao = de + pad4(dul.len);
                }
            }
            off = e + pad4(tl.len);
        }
    }

    private static List<Slice> parseV9DataUnit(byte[] buf, int start, int end) {
        List<Slice> files = new ArrayList<>();
        TlvLen tl = new TlvLen();
        int off = start;
        while (off + 8 <= end) {
            int type = (int) u32(buf, off);
            if (!readTlvLen(buf, off + 4, end, tl)) break;
            int p = tl.nextOff;
            int e = p + (int) tl.len;
            if (type == 2 && p + 4 <= e && u32(buf, p) == 32) { // Array of SISFileData
                int ao = p + 4;
                TlvLen fl = new TlvLen();
                while (ao + 4 <= e) {
                    if (!readTlvLen(buf, ao, e, fl)) break;
                    int fp = fl.nextOff;
                    int fe = fp + (int) fl.len;
                    files.add(new Slice(buf, fp, fe - fp));
                    ao = fe + pad4(fl.len);
                }
            }
            off = e + pad4(tl.len);
        }
        return files;
    }

    private static byte[] decodeV9FileData(Slice fdSlice) throws IOException {
        int start = fdSlice.off;
        int end = fdSlice.off + fdSlice.len;
        if (end - start < 8) return null;
        int type = (int) u32(fdSlice.buf, start);
        TlvLen tl = new TlvLen();
        if (!readTlvLen(fdSlice.buf, start + 4, end, tl)) return null;
        if (type == 3) { // SISCompressed
            return decodeV9Compressed(fdSlice.buf, tl.nextOff, tl.nextOff + (int) tl.len);
        }
        return null;
    }

    private static byte[] decodeV9Compressed(byte[] buf, int start, int end) throws IOException {
        if (end - start < 12) return null;
        long alg = u32(buf, start);
        long uncompLo = u32(buf, start + 4);
        long uncompHi = u32(buf, start + 8);
        if (uncompHi != 0 || uncompLo > MAX_UNCOMP_FILE) {
            throw new IOException("SISX entry exceeds maximum supported size.");
        }
        int payloadOff = start + 12;
        int payloadLen = end - payloadOff;
        if (alg == 0) { // Uncompressed
            byte[] out = new byte[payloadLen];
            System.arraycopy(buf, payloadOff, out, 0, payloadLen);
            return out;
        } else if (alg == 1) { // Zlib deflate
            return inflateZlib(buf, payloadOff, payloadLen, (int) uncompLo);
        }
        throw new IOException("Unsupported SISX compression algorithm: " + alg);
    }

    /* =========================================================================
     * Symbian OS 6-8 / S60 1st & 2nd Edition / Nokia N70 (.sis, UID3 = 0x10000419)
     * ========================================================================= */

    private static int extractSisV6(byte[] data, File destDir, int depth) throws IOException {
        if (data.length < 64) {
            throw new IOException("Truncated Symbian 6-8 SIS package.");
        }
        int nlangs = u16(data, 0x12);
        int nfiles = u16(data, 0x14);
        int opts   = u16(data, 0x24);
        int langPtr = (int) u32(data, 0x30);
        int filePtr = (int) u32(data, 0x34);
        boolean compressed = (opts & 0x08) == 0;

        if (nlangs <= 0 || nlangs > 256 || filePtr < 64 || filePtr >= data.length) {
            throw new IOException("Invalid Symbian 6-8 SIS header.");
        }

        int[] langIds = new int[nlangs];
        int englishIdx = 0;
        for (int i = 0; i < nlangs; i++) {
            if (langPtr + i * 2 + 2 <= data.length) {
                langIds[i] = u16(data, langPtr + i * 2);
                if (langIds[i] == 1) englishIdx = i; // ELangEnglish = 1
            }
        }

        if (!destDir.isDirectory() && !destDir.mkdirs()) {
            throw new IOException("Failed to create staging directory.");
        }

        int extracted = 0;
        int off = filePtr;
        for (int i = 0; i < nfiles && off + 4 <= data.length; i++) {
            int recType = (int) u32(data, off);
            if (recType == 0) { // Simple file (48 bytes)
                if (off + 48 > data.length) break;
                int ftype = (int) u32(data, off + 4);
                int dlen  = (int) u32(data, off + 20);
                int dptr  = (int) u32(data, off + 24);
                int flen  = (int) u32(data, off + 28);
                int fptr  = (int) u32(data, off + 32);
                int olen  = (int) u32(data, off + 36);
                off += 48;

                if (ftype == 1 || ftype == 4 || flen <= 0 || dlen <= 0) continue; // FileText / FileNull or empty
                if (dptr < 0 || dptr + dlen > data.length) continue;
                if (fptr < 0 || fptr + flen > data.length) continue;

                String dst = new String(data, dptr, dlen, StandardCharsets.UTF_16LE);
                String base = cleanBasename(dst);
                if (base == null || base.isEmpty()) continue;
                if ("sno.bin".equals(base) || "sts.bin".equals(base)) continue;

                byte[] payload = extractV6Blob(data, fptr, flen, olen, compressed);
                if (payload == null || payload.length == 0) continue;

                if (ftype == 2 || ((base.endsWith(".sis") || base.endsWith(".sisx"))
                        && detectFormat(payload) != Format.UNKNOWN)) {
                    extracted += extractInternal(payload, destDir, depth + 1);
                } else {
                    writeBytes(new File(destDir, base), payload);
                    extracted++;
                }
            } else if (recType == 1) { // Language-dependent file (28 + 12*nlangs + 8 bytes)
                int recSize = 28 + 12 * nlangs + 8;
                if (off + recSize > data.length) break;
                int ftype = (int) u32(data, off + 4);
                int dlen  = (int) u32(data, off + 20);
                int dptr  = (int) u32(data, off + 24);

                int flensBase = off + 28;
                int fptrsBase = flensBase + 4 * nlangs;
                int olensBase = fptrsBase + 4 * nlangs;
                off += recSize;

                if (ftype == 1 || ftype == 4 || dlen <= 0 || dptr < 0 || dptr + dlen > data.length) continue;
                String dst = new String(data, dptr, dlen, StandardCharsets.UTF_16LE);
                String base = cleanBasename(dst);
                if (base == null || base.isEmpty()) continue;
                if ("sno.bin".equals(base) || "sts.bin".equals(base)) continue;

                // Extract primary (English or first) variant
                int flen = (int) u32(data, flensBase + 4 * englishIdx);
                int fptr = (int) u32(data, fptrsBase + 4 * englishIdx);
                int olen = (int) u32(data, olensBase + 4 * englishIdx);
                if (flen > 0 && fptr >= 0 && fptr + flen <= data.length) {
                    byte[] payload = extractV6Blob(data, fptr, flen, olen, compressed);
                    if (payload != null && payload.length > 0) {
                        writeBytes(new File(destDir, base), payload);
                        extracted++;
                    }
                }

                // If a multi-language .rsc is present, also emit .r01..r05 so language switching works
                if (base.endsWith(".rsc") && base.length() > 4) {
                    String stem = base.substring(0, base.length() - 4);
                    for (int l = 0; l < nlangs; l++) {
                        int lid = langIds[l];
                        if (lid < 1 || lid > 99) continue;
                        int lf = (int) u32(data, flensBase + 4 * l);
                        int lp = (int) u32(data, fptrsBase + 4 * l);
                        int lo = (int) u32(data, olensBase + 4 * l);
                        if (lf <= 0 || lp < 0 || lp + lf > data.length) continue;
                        byte[] payload = extractV6Blob(data, lp, lf, lo, compressed);
                        if (payload != null && payload.length > 0) {
                            String langName = String.format(Locale.ROOT, "%s.r%02d", stem, lid);
                            writeBytes(new File(destDir, langName), payload);
                            extracted++;
                        }
                    }
                }
            } else if (recType == 2) { // Option record
                if (off + 8 > data.length) break;
                int nopts = (int) u32(data, off + 4);
                off += 8 + nopts * nlangs * 8;
            } else if (recType == 3 || recType == 4) { // IF / ELSEIF
                if (off + 8 > data.length) break;
                int exprLen = (int) u32(data, off + 4);
                off += 8 + exprLen;
            } else if (recType == 5 || recType == 6) { // ELSE / ENDIF
                off += 4;
            } else {
                break;
            }
        }
        return extracted;
    }

    private static byte[] extractV6Blob(byte[] data, int fptr, int flen, int olen, boolean compressed)
            throws IOException {
        if (!compressed) {
            byte[] out = new byte[flen];
            System.arraycopy(data, fptr, out, 0, flen);
            return out;
        }
        try {
            return inflateZlib(data, fptr, flen, olen > 0 ? olen : flen * 2);
        } catch (IOException e) {
            // Fallback for uncompressed blobs inside a compressed-flag package
            if (olen == 0 || flen == olen) {
                byte[] out = new byte[flen];
                System.arraycopy(data, fptr, out, 0, flen);
                return out;
            }
            throw e;
        }
    }

    /* =========================================================================
     * Helpers
     * ========================================================================= */

    private static byte[] inflateZlib(byte[] src, int off, int len, int hintLen) throws IOException {
        Inflater inf = new Inflater();
        try {
            inf.setInput(src, off, len);
            int initCap = Math.min(Math.max(hintLen, 256), 4 * 1024 * 1024);
            ByteArrayOutputStream baos = new ByteArrayOutputStream(initCap);
            byte[] tmp = new byte[16384];
            int total = 0;
            while (!inf.finished()) {
                int n = inf.inflate(tmp);
                if (n > 0) {
                    total += n;
                    if (total > MAX_UNCOMP_FILE) {
                        throw new IOException("Inflated SIS entry exceeds size limit.");
                    }
                    baos.write(tmp, 0, n);
                } else if (inf.needsInput() || inf.needsDictionary()) {
                    break;
                }
            }
            return baos.toByteArray();
        } catch (DataFormatException e) {
            throw new IOException("Corrupt zlib stream in SIS/SISX package: " + e.getMessage(), e);
        } finally {
            inf.end();
        }
    }

    private static String cleanBasename(String symbianPath) {
        if (symbianPath == null) return null;
        String s = symbianPath.trim().replace('\\', '/');
        int idx = s.lastIndexOf('/');
        if (idx >= 0) s = s.substring(idx + 1);
        s = s.trim();
        if (s.isEmpty() || "..".equals(s) || ".".equals(s) || s.indexOf('\0') >= 0) return null;
        return s.toLowerCase(Locale.ROOT);
    }

    private static void writeBytes(File outFile, byte[] bytes) throws IOException {
        try (FileOutputStream fos = new FileOutputStream(outFile)) {
            fos.write(bytes);
        }
    }

    private static int u16(byte[] b, int off) {
        return (b[off] & 0xFF) | ((b[off + 1] & 0xFF) << 8);
    }

    private static long u32(byte[] b, int off) {
        return ((long) (b[off] & 0xFF))
                | (((long) (b[off + 1] & 0xFF)) << 8)
                | (((long) (b[off + 2] & 0xFF)) << 16)
                | (((long) (b[off + 3] & 0xFF)) << 24);
    }
}
