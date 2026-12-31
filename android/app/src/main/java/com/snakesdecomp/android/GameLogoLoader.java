package com.snakesdecomp.android;

import android.content.Context;
import android.graphics.Bitmap;

import java.io.ByteArrayOutputStream;
import java.io.File;
import java.io.FileInputStream;
import java.io.IOException;
import java.nio.charset.StandardCharsets;
import java.util.zip.DataFormatException;
import java.util.zip.Inflater;

import javax.crypto.Cipher;
import javax.crypto.spec.SecretKeySpec;

/**
 * Clean-room runtime decoder that reads the authentic Snakes logo sprite (mainlogo.spt)
 * directly from the user's own imported N-Gage (.pak) or Symbian S60 3rd Edition (.pakc)
 * archive at launch time. Zero copyrighted game graphics are stored in the APK.
 */
public final class GameLogoLoader {

    private static final String[] S60_PAKC_KEYS = {
            "asefcsee", "sddfcer4", "3434frdc", "fvbtgrsf", "34fgrfgf"
    };

    public static final class DecodedSprite {
        public final int width;
        public final int height;
        public final int[] argb;

        DecodedSprite(int width, int height, int[] argb) {
            this.width = width;
            this.height = height;
            this.argb = argb;
        }
    }

    private GameLogoLoader() {}

    /**
     * Loads mainlogo.spt from the user's imported game directory, returning null if
     * game files have not yet been imported or cannot be decoded.
     */
    public static Bitmap loadMainLogo(Context ctx) {
        DecodedSprite sp = loadSpriteFromDir(GameDataManager.getAppDir(ctx), "mainlogo.spt");
        if (sp == null || sp.width <= 0 || sp.height <= 0) return null;
        return Bitmap.createBitmap(sp.argb, sp.width, sp.height, Bitmap.Config.ARGB_8888);
    }

    public static DecodedSprite loadSpriteFromDir(File appDir, String entryName) {
        if (appDir == null || !appDir.isDirectory()) return null;
        File pakFile = findFileCI(appDir, "6r45-zz01.pak");
        if (pakFile == null) {
            pakFile = findFileCI(appDir, "6r45-zz01.pakc");
        }
        if (pakFile == null || !pakFile.isFile()) return null;

        try {
            byte[] fileBytes = readFile(pakFile);
            byte[] pakRaw = unpackPak(fileBytes);
            if (pakRaw == null) return null;
            byte[] spt = findPakEntry(pakRaw, entryName);
            if (spt == null) return null;
            return decodeSptFrame0(spt);
        } catch (Exception ignored) {
            return null;
        }
    }

    private static byte[] unpackPak(byte[] data) throws Exception {
        if (data == null || data.length < 24) return null;
        byte[] plain = data;
        if (!hasPakMagic(plain, 0)) {
            plain = decryptPakc(data);
            if (plain == null || !hasPakMagic(plain, 0)) return null;
        }
        int skip = (plain[9] & 0xFF) * 2;
        int pos = 10 + skip + 9;
        if (pos + 4 >= plain.length) return null;
        int uncompLen = (int) u32le(plain, pos);
        pos += 4;
        if (uncompLen <= 0 || uncompLen > 16 * 1024 * 1024) return null;
        return inflateZlib(plain, pos, plain.length - pos, uncompLen);
    }

    private static byte[] decryptPakc(byte[] enc) {
        if (enc.length < 16) return null;
        int nBlocks = enc.length / 8;
        int usableLen = nBlocks * 8;
        for (String keyStr : S60_PAKC_KEYS) {
            try {
                Cipher cipher = Cipher.getInstance("Blowfish/ECB/NoPadding");
                cipher.init(Cipher.DECRYPT_MODE,
                        new SecretKeySpec(keyStr.getBytes(StandardCharsets.US_ASCII), "Blowfish"));
                // Quick check on first 16 bytes for orig_len + F7 D3 1F 10 magic
                byte[] probe = cipher.doFinal(enc, 0, 16);
                if (!hasPakMagic(probe, 4)) continue;

                long origLen = u32le(probe, 0);
                if (origLen < 24 || origLen > usableLen - 4L) continue;

                byte[] dec = cipher.doFinal(enc, 0, usableLen);
                byte[] out = new byte[(int) origLen];
                System.arraycopy(dec, 4, out, 0, (int) origLen);
                return out;
            } catch (Exception ignored) {
            }
        }
        return null;
    }

    private static byte[] findPakEntry(byte[] raw, String target) {
        int cur = 0;
        while (cur + 0x20 <= raw.length) {
            int nameOff = (int) u32le(raw, cur + 0x04);
            int dataSz  = (int) u32le(raw, cur + 0x0C);
            int dataOff = (int) u32le(raw, cur + 0x10);
            int nextDel = (int) u32le(raw, cur + 0x1C);
            if (nameOff >= 0 && nameOff < raw.length) {
                int end = nameOff;
                while (end < raw.length && raw[end] != 0) end++;
                String name = new String(raw, nameOff, end - nameOff, StandardCharsets.US_ASCII);
                if (name.equalsIgnoreCase(target)) {
                    if (dataOff >= 0 && dataSz > 0 && dataOff + dataSz <= raw.length) {
                        byte[] out = new byte[dataSz];
                        System.arraycopy(raw, dataOff, out, 0, dataSz);
                        return out;
                    }
                    return null;
                }
            }
            if (nextDel == 0) break;
            cur += 0x20;
        }
        return null;
    }

    private static DecodedSprite decodeSptFrame0(byte[] spt) {
        if (spt.length < 16) return null;
        int pos = 0;
        int flags = spt[pos++] & 0xFF;
        int numFrames = u32be(spt, pos); pos += 4;
        int width     = u32be(spt, pos); pos += 4;
        int height    = u32be(spt, pos); pos += 4;
        if ((flags & 4) != 0) {
            pos += 8; // originX, originY
        }
        boolean compressed = (flags & 2) != 0;
        if (numFrames <= 0 || width <= 0 || height <= 0 || width > 1024 || height > 1024) {
            return null;
        }
        if (pos >= spt.length) return null;
        int numColors = spt[pos++] & 0xFF;
        if (pos + numColors * 2 > spt.length) return null;

        int[] pal = new int[256];
        for (int i = 0; i < numColors; i++) {
            int col16 = u16be(spt, pos);
            pos += 2;
            int a = ((col16 >> 12) & 0xF) * 17;
            int r = ((col16 >> 8)  & 0xF) * 17;
            int g = ((col16 >> 4)  & 0xF) * 17;
            int b = (col16         & 0xF) * 17;
            // Make pure pitch-black background transparent if sprite uses opaque black matte
            pal[i] = (a << 24) | (r << 16) | (g << 8) | b;
        }

        boolean is2bpp = numColors <= 4;
        boolean is4bpp = !is2bpp && numColors <= 16;
        int totalPx = width * height;
        int[] dst = new int[totalPx];

        if (compressed) {
            if (pos + 4 > spt.length) return null;
            int clen = u32be(spt, pos); pos += 4;
            if (clen <= 0 || pos + clen > spt.length) return null;
            int si = pos;
            int sEnd = pos + clen;
            int di = 0;
            if (is4bpp || is2bpp) {
                while (si < sEnd && di < totalPx) {
                    int b = spt[si++] & 0xFF;
                    int col = pal[b & 0x0F];
                    int run = 1;
                    if ((b & 0x80) != 0) {
                        run = (b & 0x70) >> 4;
                        if (run == 0) {
                            int shift = 0;
                            int nb;
                            do {
                                if (si >= sEnd) break;
                                nb = spt[si++] & 0xFF;
                                run |= (nb & 0x7F) << shift;
                                shift += 7;
                            } while ((nb & 0x80) != 0);
                        }
                    }
                    while (run-- > 0 && di < totalPx) dst[di++] = col;
                }
            } else {
                while (si < sEnd && di < totalPx) {
                    int b = spt[si++] & 0xFF;
                    int col = pal[b & 0x7F];
                    int run = 1;
                    if ((b & 0x80) != 0) {
                        run = 0;
                        int shift = 0;
                        int nb;
                        do {
                            if (si >= sEnd) break;
                            nb = spt[si++] & 0xFF;
                            run |= (nb & 0x7F) << shift;
                            shift += 7;
                        } while ((nb & 0x80) != 0);
                    }
                    while (run-- > 0 && di < totalPx) dst[di++] = col;
                }
            }
        } else {
            int di = 0;
            if (is2bpp) {
                while (pos < spt.length && di < totalPx) {
                    int b = spt[pos++] & 0xFF;
                    for (int sh = 0; sh < 8 && di < totalPx; sh += 2) {
                        dst[di++] = pal[(b >> sh) & 3];
                    }
                }
            } else if (is4bpp) {
                while (pos < spt.length && di < totalPx) {
                    int b = spt[pos++] & 0xFF;
                    dst[di++] = pal[b & 0x0F];
                    if (di < totalPx) dst[di++] = pal[(b >> 4) & 0x0F];
                }
            } else {
                while (pos < spt.length && di < totalPx) {
                    dst[di++] = pal[spt[pos++] & 0xFF];
                }
            }
        }

        // Convert opaque pure black edge pixels to transparent so the logo floats seamlessly
        for (int i = 0; i < totalPx; i++) {
            if ((dst[i] & 0x00FFFFFF) == 0) {
                dst[i] = 0x00000000;
            }
        }

        return new DecodedSprite(width, height, dst);
    }

    private static boolean hasPakMagic(byte[] b, int off) {
        return b.length >= off + 4
                && (b[off] & 0xFF) == 0xF7
                && (b[off + 1] & 0xFF) == 0xD3
                && (b[off + 2] & 0xFF) == 0x1F
                && (b[off + 3] & 0xFF) == 0x10;
    }

    private static byte[] inflateZlib(byte[] src, int off, int len, int expected) throws IOException {
        Inflater inf = new Inflater();
        try {
            inf.setInput(src, off, len);
            ByteArrayOutputStream baos = new ByteArrayOutputStream(expected);
            byte[] buf = new byte[16384];
            while (!inf.finished()) {
                int n = inf.inflate(buf);
                if (n > 0) baos.write(buf, 0, n);
                else if (inf.needsInput() || inf.needsDictionary()) break;
            }
            return baos.toByteArray();
        } catch (DataFormatException e) {
            throw new IOException("Inflate failed", e);
        } finally {
            inf.end();
        }
    }

    private static byte[] readFile(File f) throws IOException {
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

    private static File findFileCI(File dir, String target) {
        File direct = new File(dir, target);
        if (direct.isFile()) return direct;
        File[] list = dir.listFiles();
        if (list == null) return null;
        for (File f : list) {
            if (f.isFile() && f.getName().equalsIgnoreCase(target)) return f;
        }
        return null;
    }

    private static long u32le(byte[] b, int o) {
        return ((long) (b[o] & 0xFF))
                | (((long) (b[o + 1] & 0xFF)) << 8)
                | (((long) (b[o + 2] & 0xFF)) << 16)
                | (((long) (b[o + 3] & 0xFF)) << 24);
    }

    private static int u32be(byte[] b, int o) {
        return ((b[o] & 0xFF) << 24)
                | ((b[o + 1] & 0xFF) << 16)
                | ((b[o + 2] & 0xFF) << 8)
                | (b[o + 3] & 0xFF);
    }

    private static int u16be(byte[] b, int o) {
        return ((b[o] & 0xFF) << 8) | (b[o + 1] & 0xFF);
    }
}
