/**
 * Zero-dependency browser archive & Symbian installer extractor for Snakes HD.
 *
 * Supports:
 *   - ZIP archives (STORE + DEFLATE via native DecompressionStream('deflate-raw'))
 *   - Symbian OS 9 / S60 3rd Edition (.sis / .sisx, UID1 = 0x10201A7A)
 *   - Symbian OS 6-8 / S60 1st & 2nd Edition / Nokia N70 (.sis, UID3 = 0x10000419)
 *   - Loose files / folders (.pak / .pakc / .r01..r05 / .app)
 *   - Minimal STORE ZIP generator for exporting save backups (snakes-saves-backup.zip)
 *
 * Mirrors port/android/app/src/main/java/com/snakeshd/android/SymbianSisExtractor.java.
 */

const UID1_SISX_V9 = 0x10201A7A;
const UID3_SIS_V6 = 0x10000419;
const MAX_RECURSION = 3;
const MAX_UNCOMP_FILE = 32 * 1024 * 1024;

const textDecoderUtf16 = new TextDecoder('utf-16le');
const textDecoderUtf8 = new TextDecoder('utf-8');
const textEncoderUtf8 = new TextEncoder();

function u16(b, off) {
  return b[off] | (b[off + 1] << 8);
}

function u32(b, off) {
  return (
    (b[off] |
      (b[off + 1] << 8) |
      (b[off + 2] << 16) |
      (b[off + 3] << 24)) >>> 0
  );
}

function w16(b, off, v) {
  b[off] = v & 0xff;
  b[off + 1] = (v >>> 8) & 0xff;
}

function w32(b, off, v) {
  b[off] = v & 0xff;
  b[off + 1] = (v >>> 8) & 0xff;
  b[off + 2] = (v >>> 16) & 0xff;
  b[off + 3] = (v >>> 24) & 0xff;
}

export function cleanBasename(rawPath) {
  if (!rawPath) return null;
  let s = String(rawPath).trim().replace(/\\/g, '/');
  const idx = s.lastIndexOf('/');
  if (idx >= 0) s = s.slice(idx + 1);
  s = s.trim();
  if (!s || s === '.' || s === '..' || s.includes('\0')) return null;
  return s.toLowerCase();
}

export function detectSisFormat(bytes) {
  if (!bytes || bytes.length < 12) return 'unknown';
  if (u32(bytes, 0) === UID1_SISX_V9) return 'sisx_v9';
  if (u32(bytes, 8) === UID3_SIS_V6) return 'sis_v6';
  return 'unknown';
}

export function isZipBytes(bytes) {
  return (
    bytes &&
    bytes.length >= 22 &&
    bytes[0] === 0x50 &&
    bytes[1] === 0x4b &&
    (bytes[2] === 0x03 || bytes[2] === 0x05) &&
    (bytes[3] === 0x04 || bytes[3] === 0x06)
  );
}

async function decompressStream(bytes, format) {
  if (typeof DecompressionStream === 'undefined') {
    throw new Error('This browser lacks native DecompressionStream support.');
  }
  const ds = new DecompressionStream(format);
  const writer = ds.writable.getWriter();
  const writePromise = writer.write(bytes).then(() => writer.close());
  const reader = ds.readable.getReader();
  const chunks = [];
  let total = 0;

  while (true) {
    const { done, value } = await reader.read();
    if (done) break;
    total += value.byteLength;
    if (total > MAX_UNCOMP_FILE) {
      await reader.cancel();
      throw new Error('Decompressed archive entry exceeds 32 MB safety limit.');
    }
    chunks.push(value);
  }
  await writePromise;

  const out = new Uint8Array(total);
  let pos = 0;
  for (const c of chunks) {
    out.set(c, pos);
    pos += c.byteLength;
  }
  return out;
}

async function inflateZlib(src, off, len) {
  return decompressStream(src.subarray(off, off + len), 'deflate');
}

async function inflateRaw(src, off, len) {
  return decompressStream(src.subarray(off, off + len), 'deflate-raw');
}

/* =========================================================================
 * ZIP Reader (End-of-Central-Directory + STORE / DEFLATE)
 * ========================================================================= */

export async function extractZipEntries(bytes) {
  const out = new Map();
  if (!bytes || bytes.length < 22) {
    throw new Error('Truncated ZIP archive.');
  }

  // Locate End of Central Directory (0x06054b50) scanning backwards from tail
  const minEocd = Math.max(0, bytes.length - 65557);
  let eocdOff = -1;
  for (let i = bytes.length - 22; i >= minEocd; i--) {
    if (u32(bytes, i) === 0x06054b50) {
      eocdOff = i;
      break;
    }
  }
  if (eocdOff < 0) {
    throw new Error('Invalid ZIP archive (missing End of Central Directory).');
  }

  const totalEntries = u16(bytes, eocdOff + 10);
  const cdSize = u32(bytes, eocdOff + 12);
  const cdOff = u32(bytes, eocdOff + 16);

  if (cdOff + cdSize > bytes.length) {
    throw new Error('Corrupt ZIP central directory.');
  }

  let off = cdOff;
  for (let i = 0; i < totalEntries && off + 46 <= bytes.length; i++) {
    if (u32(bytes, off) !== 0x02014b50) break;
    const method = u16(bytes, off + 10);
    const compSize = u32(bytes, off + 20);
    const uncompSize = u32(bytes, off + 24);
    const nameLen = u16(bytes, off + 28);
    const extraLen = u16(bytes, off + 30);
    const commentLen = u16(bytes, off + 32);
    const localHdrOff = u32(bytes, off + 42);

    const nameRaw = textDecoderUtf8.decode(bytes.subarray(off + 46, off + 46 + nameLen));
    off += 46 + nameLen + extraLen + commentLen;

    if (nameRaw.endsWith('/') || uncompSize > MAX_UNCOMP_FILE) continue;
    if (localHdrOff + 30 > bytes.length || u32(bytes, localHdrOff) !== 0x04034b50) continue;

    const lNameLen = u16(bytes, localHdrOff + 26);
    const lExtraLen = u16(bytes, localHdrOff + 28);
    const dataOff = localHdrOff + 30 + lNameLen + lExtraLen;
    if (dataOff + compSize > bytes.length) continue;

    let payload;
    if (method === 0) {
      payload = bytes.slice(dataOff, dataOff + compSize);
    } else if (method === 8) {
      payload = await inflateRaw(bytes, dataOff, compSize);
    } else {
      continue;
    }

    const base = cleanBasename(nameRaw);
    if (base) out.set(base, payload);
  }
  return out;
}

/* =========================================================================
 * Symbian OS 9 / S60 3rd Edition (.sis / .sisx, TLV container)
 * ========================================================================= */

function readTlvLen(buf, off, end) {
  if (off + 4 > end) return null;
  const lo = u32(buf, off);
  let len;
  let nextOff;
  if ((lo & 0x80000000) !== 0) {
    if (off + 8 > end) return null;
    const hi = u32(buf, off + 4);
    len = hi * 0x100000000 + (lo & 0x7fffffff);
    nextOff = off + 8;
  } else {
    len = lo;
    nextOff = off + 4;
  }
  if (len < 0 || nextOff + len > end) return null;
  return { len, nextOff };
}

function pad4(len) {
  return (4 - (len & 3)) & 3;
}

async function decodeV9Compressed(buf, start, end) {
  if (end - start < 12) return null;
  const alg = u32(buf, start);
  const uncompLo = u32(buf, start + 4);
  const uncompHi = u32(buf, start + 8);
  if (uncompHi !== 0 || uncompLo > MAX_UNCOMP_FILE) {
    throw new Error('SISX entry exceeds 32 MB safety limit.');
  }
  const payloadOff = start + 12;
  const payloadLen = end - payloadOff;
  if (alg === 0) return buf.slice(payloadOff, end);
  if (alg === 1) return inflateZlib(buf, payloadOff, payloadLen);
  throw new Error(`Unsupported SISX compression algorithm: ${alg}`);
}

function parseV9FileDesc(buf, start, end, dataIndex) {
  if (end - start < 36) return null;
  if (u32(buf, start) !== 1) return null;
  const sl = readTlvLen(buf, start + 4, end);
  if (!sl) return null;
  const target = textDecoderUtf16.decode(buf.subarray(sl.nextOff, sl.nextOff + sl.len));
  const tail = end - 28;
  if (tail < sl.nextOff + sl.len) return null;
  const operation = u32(buf, tail);
  const uncompLo = u32(buf, tail + 16);
  const uncompHi = u32(buf, tail + 20);
  const uncompressedLength = uncompHi * 0x100000000 + uncompLo;
  const fileIndex = u32(buf, tail + 24);
  return { target, dataIndex, fileIndex, operation, uncompressedLength };
}

function parseV9Conditional(buf, start, end, dataIndex, descs) {
  let off = start;
  while (off + 8 <= end) {
    const type = u32(buf, off);
    const tl = readTlvLen(buf, off + 4, end);
    if (!tl) break;
    const p = tl.nextOff;
    const e = p + tl.len;
    if (type === 28) {
      parseV9InstallBlock(buf, p, e, dataIndex, descs);
    } else if (type === 2 && p + 4 <= e && u32(buf, p) === 27) {
      let ao = p + 4;
      while (ao + 4 <= e) {
        const al = readTlvLen(buf, ao, e);
        if (!al) break;
        parseV9Conditional(buf, al.nextOff, al.nextOff + al.len, dataIndex, descs);
        ao = al.nextOff + al.len + pad4(al.len);
      }
    }
    off = e + pad4(tl.len);
  }
}

function parseV9InstallBlock(buf, start, end, dataIndex, descs) {
  let off = start;
  while (off + 8 <= end) {
    const type = u32(buf, off);
    const tl = readTlvLen(buf, off + 4, end);
    if (!tl) break;
    const p = tl.nextOff;
    const e = p + tl.len;
    if (type === 2 && p + 4 <= e) {
      const elemType = u32(buf, p);
      let ao = p + 4;
      while (ao + 4 <= e) {
        const al = readTlvLen(buf, ao, e);
        if (!al) break;
        const ap = al.nextOff;
        const ae = ap + al.len;
        if (elemType === 24) {
          const fd = parseV9FileDesc(buf, ap, ae, dataIndex);
          if (fd) descs.push(fd);
        } else if (elemType === 13) {
          parseV9Controller(buf, ap, ae, descs);
        } else if (elemType === 26 || elemType === 27) {
          parseV9Conditional(buf, ap, ae, dataIndex, descs);
        }
        ao = ae + pad4(al.len);
      }
    }
    off = e + pad4(tl.len);
  }
}

function parseV9Controller(buf, start, end, descs) {
  let dataIndex = 0;
  let off = start;
  while (off + 8 <= end) {
    const type = u32(buf, off);
    const tl = readTlvLen(buf, off + 4, end);
    if (!tl) break;
    if (type === 40 && tl.len >= 4) dataIndex = u32(buf, tl.nextOff);
    off = tl.nextOff + tl.len + pad4(tl.len);
  }
  off = start;
  while (off + 8 <= end) {
    const type = u32(buf, off);
    const tl = readTlvLen(buf, off + 4, end);
    if (!tl) break;
    if (type === 28) {
      parseV9InstallBlock(buf, tl.nextOff, tl.nextOff + tl.len, dataIndex, descs);
    }
    off = tl.nextOff + tl.len + pad4(tl.len);
  }
}

function parseV9DataUnit(buf, start, end) {
  const files = [];
  let off = start;
  while (off + 8 <= end) {
    const type = u32(buf, off);
    const tl = readTlvLen(buf, off + 4, end);
    if (!tl) break;
    const p = tl.nextOff;
    const e = p + tl.len;
    if (type === 2 && p + 4 <= e && u32(buf, p) === 32) {
      let ao = p + 4;
      while (ao + 4 <= e) {
        const fl = readTlvLen(buf, ao, e);
        if (!fl) break;
        files.push({ buf, off: fl.nextOff, len: fl.len });
        ao = fl.nextOff + fl.len + pad4(fl.len);
      }
    }
    off = e + pad4(tl.len);
  }
  return files;
}

function parseV9Data(buf, start, end, dataUnits) {
  let off = start;
  while (off + 8 <= end) {
    const type = u32(buf, off);
    const tl = readTlvLen(buf, off + 4, end);
    if (!tl) break;
    const p = tl.nextOff;
    const e = p + tl.len;
    if (type === 2 && p + 4 <= e && u32(buf, p) === 31) {
      let ao = p + 4;
      while (ao + 4 <= e) {
        const dul = readTlvLen(buf, ao, e);
        if (!dul) break;
        dataUnits.push(parseV9DataUnit(buf, dul.nextOff, dul.nextOff + dul.len));
        ao = dul.nextOff + dul.len + pad4(dul.len);
      }
    }
    off = e + pad4(tl.len);
  }
}

async function parseV9Contents(buf, start, end, descs, dataUnits) {
  let off = start;
  while (off + 8 <= end) {
    const type = u32(buf, off);
    const tl = readTlvLen(buf, off + 4, end);
    if (!tl) break;
    const p = tl.nextOff;
    const e = p + tl.len;
    if (type === 3) {
      const uncomp = await decodeV9Compressed(buf, p, e);
      if (uncomp && uncomp.length >= 8 && u32(uncomp, 0) === 13) {
        const ctl = readTlvLen(uncomp, 4, uncomp.length);
        if (ctl) parseV9Controller(uncomp, ctl.nextOff, ctl.nextOff + ctl.len, descs);
      }
    } else if (type === 13) {
      parseV9Controller(buf, p, e, descs);
    } else if (type === 30) {
      parseV9Data(buf, p, e, dataUnits);
    }
    off = e + pad4(tl.len);
  }
}

async function decodeV9FileData(slice) {
  const start = slice.off;
  const end = slice.off + slice.len;
  if (end - start < 8) return null;
  const type = u32(slice.buf, start);
  const tl = readTlvLen(slice.buf, start + 4, end);
  if (!tl) return null;
  if (type === 3) return decodeV9Compressed(slice.buf, tl.nextOff, tl.nextOff + tl.len);
  return null;
}

async function extractSisV9(data, outMap, depth) {
  if (data.length < 24) throw new Error('Truncated Symbian 9 SISX package.');
  const descs = [];
  const dataUnits = [];

  let off = 16;
  while (off + 8 <= data.length) {
    const type = u32(data, off);
    const tl = readTlvLen(data, off + 4, data.length);
    if (!tl) break;
    const p = tl.nextOff;
    const e = p + tl.len;
    if (type === 12) await parseV9Contents(data, p, e, descs, dataUnits);
    else if (type === 13) parseV9Controller(data, p, e, descs);
    else if (type === 30) parseV9Data(data, p, e, dataUnits);
    off = e + pad4(tl.len);
  }

  if (descs.length === 0 || dataUnits.length === 0) {
    throw new Error('No installable files found in Symbian 9 SIS/SISX package.');
  }

  for (const fd of descs) {
    if ((fd.operation !== 1 && fd.operation !== 2) || fd.uncompressedLength <= 0) continue;
    if (fd.dataIndex < 0 || fd.dataIndex >= dataUnits.length) continue;
    const unit = dataUnits[fd.dataIndex];
    if (fd.fileIndex < 0 || fd.fileIndex >= unit.length) continue;

    const fileBytes = await decodeV9FileData(unit[fd.fileIndex]);
    if (!fileBytes || fileBytes.length === 0) continue;

    const base = cleanBasename(fd.target);
    if (!base || base === 'sno.bin' || base === 'sts.bin') continue;

    if ((base.endsWith('.sis') || base.endsWith('.sisx')) && detectSisFormat(fileBytes) !== 'unknown') {
      await extractSisInternal(fileBytes, outMap, depth + 1);
      continue;
    }
    outMap.set(base, fileBytes);
  }
}

/* =========================================================================
 * Symbian OS 6-8 / S60 1st & 2nd Edition (.sis, UID3 = 0x10000419)
 * ========================================================================= */

async function extractV6Blob(data, fptr, flen, olen, compressed) {
  if (!compressed) return data.slice(fptr, fptr + flen);
  try {
    return await inflateZlib(data, fptr, flen);
  } catch (err) {
    if (olen === 0 || flen === olen) return data.slice(fptr, fptr + flen);
    throw err;
  }
}

async function extractSisV6(data, outMap, depth) {
  if (data.length < 64) throw new Error('Truncated Symbian 6-8 SIS package.');
  const nlangs = u16(data, 0x12);
  const nfiles = u16(data, 0x14);
  const opts = u16(data, 0x24);
  const langPtr = u32(data, 0x30);
  const filePtr = u32(data, 0x34);
  const compressed = (opts & 0x08) === 0;

  if (nlangs <= 0 || nlangs > 256 || filePtr < 64 || filePtr >= data.length) {
    throw new Error('Invalid Symbian 6-8 SIS header.');
  }

  const langIds = [];
  let englishIdx = 0;
  for (let i = 0; i < nlangs; i++) {
    const lid = langPtr + i * 2 + 2 <= data.length ? u16(data, langPtr + i * 2) : 0;
    langIds.push(lid);
    if (lid === 1) englishIdx = i;
  }

  let off = filePtr;
  for (let i = 0; i < nfiles && off + 4 <= data.length; i++) {
    const recType = u32(data, off);
    if (recType === 0) {
      if (off + 48 > data.length) break;
      const ftype = u32(data, off + 4);
      const dlen = u32(data, off + 20);
      const dptr = u32(data, off + 24);
      const flen = u32(data, off + 28);
      const fptr = u32(data, off + 32);
      const olen = u32(data, off + 36);
      off += 48;

      if (ftype === 1 || ftype === 4 || flen <= 0 || dlen <= 0) continue;
      if (dptr + dlen > data.length || fptr + flen > data.length) continue;

      const dst = textDecoderUtf16.decode(data.subarray(dptr, dptr + dlen));
      const base = cleanBasename(dst);
      if (!base || base === 'sno.bin' || base === 'sts.bin') continue;

      const payload = await extractV6Blob(data, fptr, flen, olen, compressed);
      if (!payload || payload.length === 0) continue;

      if (
        ftype === 2 ||
        ((base.endsWith('.sis') || base.endsWith('.sisx')) && detectSisFormat(payload) !== 'unknown')
      ) {
        await extractSisInternal(payload, outMap, depth + 1);
      } else {
        outMap.set(base, payload);
      }
    } else if (recType === 1) {
      const recSize = 28 + 12 * nlangs + 8;
      if (off + recSize > data.length) break;
      const ftype = u32(data, off + 4);
      const dlen = u32(data, off + 20);
      const dptr = u32(data, off + 24);
      const flensBase = off + 28;
      const fptrsBase = flensBase + 4 * nlangs;
      const olensBase = fptrsBase + 4 * nlangs;
      off += recSize;

      if (ftype === 1 || ftype === 4 || dlen <= 0 || dptr + dlen > data.length) continue;
      const dst = textDecoderUtf16.decode(data.subarray(dptr, dptr + dlen));
      const base = cleanBasename(dst);
      if (!base || base === 'sno.bin' || base === 'sts.bin') continue;

      const flen = u32(data, flensBase + 4 * englishIdx);
      const fptr = u32(data, fptrsBase + 4 * englishIdx);
      const olen = u32(data, olensBase + 4 * englishIdx);
      if (flen > 0 && fptr + flen <= data.length) {
        const payload = await extractV6Blob(data, fptr, flen, olen, compressed);
        if (payload && payload.length > 0) outMap.set(base, payload);
      }

      if (base.endsWith('.rsc') && base.length > 4) {
        const stem = base.slice(0, -4);
        for (let l = 0; l < nlangs; l++) {
          const lid = langIds[l];
          if (lid < 1 || lid > 99) continue;
          const lf = u32(data, flensBase + 4 * l);
          const lp = u32(data, fptrsBase + 4 * l);
          const lo = u32(data, olensBase + 4 * l);
          if (lf <= 0 || lp + lf > data.length) continue;
          const payload = await extractV6Blob(data, lp, lf, lo, compressed);
          if (payload && payload.length > 0) {
            const langName = `${stem}.r${String(lid).padStart(2, '0')}`;
            outMap.set(langName, payload);
          }
        }
      }
    } else if (recType === 2) {
      if (off + 8 > data.length) break;
      const nopts = u32(data, off + 4);
      off += 8 + nopts * nlangs * 8;
    } else if (recType === 3 || recType === 4) {
      if (off + 8 > data.length) break;
      const exprLen = u32(data, off + 4);
      off += 8 + exprLen;
    } else if (recType === 5 || recType === 6) {
      off += 4;
    } else {
      break;
    }
  }
}

async function extractSisInternal(data, outMap, depth) {
  if (depth > MAX_RECURSION) return;
  const fmt = detectSisFormat(data);
  if (fmt === 'sisx_v9') {
    await extractSisV9(data, outMap, depth);
  } else if (fmt === 'sis_v6') {
    await extractSisV6(data, outMap, depth);
  } else {
    throw new Error('Unrecognized Symbian SIS/SISX package header.');
  }
}

/* =========================================================================
 * Unified Importer (Accepts File[], .zip, .sis/.sisx, loose .pak/.pakc)
 * ========================================================================= */

const RELEVANT_RE = /^(6r45[-_].*|6r45\..*|arena\.cfg)$/i;

export async function collectGameAssets(fileList) {
  const out = new Map();
  const files = Array.from(fileList || []);

  async function ingestBuffer(name, bytes, depth = 0) {
    if (!bytes || bytes.length === 0 || depth > MAX_RECURSION) return;
    const base = cleanBasename(name);
    if (!base) return;
    if (base === 'sno.bin' || base === 'sts.bin') return;

    if (isZipBytes(bytes)) {
      const entries = await extractZipEntries(bytes);
      for (const [entryName, entryBytes] of entries.entries()) {
        await ingestBuffer(entryName, entryBytes, depth + 1);
      }
      return;
    }

    if (detectSisFormat(bytes) !== 'unknown') {
      const sisOut = new Map();
      await extractSisInternal(bytes, sisOut, 0);
      for (const [entryName, entryBytes] of sisOut.entries()) {
        if (entryName !== 'sno.bin' && entryName !== 'sts.bin') {
          out.set(entryName, entryBytes);
        }
      }
      return;
    }

    if (RELEVANT_RE.test(base) || base.endsWith('.pak') || base.endsWith('.pakc') || /\.r\d\d$/i.test(base)) {
      out.set(base, bytes);
    }
  }

  for (const file of files) {
    const ab = await file.arrayBuffer();
    await ingestBuffer(file.name, new Uint8Array(ab), 0);
  }

  return out;
}

export function validateAssetMap(fileMap) {
  const hasPak = [false, false, false, false, false];
  let isS60v3 = false;
  let hasApp = false;

  for (const [name, data] of fileMap.entries()) {
    if (!data || data.length === 0) continue;
    const low = name.toLowerCase();
    if (low === '6r45_1.app') hasApp = true;
    for (let i = 0; i < 5; i++) {
      const pak = `6r45-zz0${i + 1}.pak`;
      const pakc = `6r45-zz0${i + 1}.pakc`;
      if (low === pak) hasPak[i] = true;
      if (low === pakc) {
        hasPak[i] = true;
        isS60v3 = true;
      }
    }
  }

  const missing = [];
  for (let i = 0; i < 5; i++) {
    if (!hasPak[i]) missing.push(`6r45-zz0${i + 1}.pak`);
  }

  const edition = isS60v3
    ? 'S60 3rd Ed (Ready)'
    : hasApp
      ? 'N-Gage 6R45 (Ready)'
      : 'Symbian S60 (Ready)';

  return {
    ok: missing.length === 0,
    missing,
    edition,
    count: fileMap.size,
  };
}

/* =========================================================================
 * Minimal Zero-Dependency STORE ZIP Writer (for Save Backups)
 * ========================================================================= */

const CRC32_TABLE = (() => {
  const t = new Uint32Array(256);
  for (let n = 0; n < 256; n++) {
    let c = n;
    for (let k = 0; k < 8; k++) {
      c = (c & 1) !== 0 ? 0xedb88320 ^ (c >>> 1) : c >>> 1;
    }
    t[n] = c >>> 0;
  }
  return t;
})();

function crc32(bytes) {
  let c = 0xffffffff;
  for (let i = 0; i < bytes.length; i++) {
    c = CRC32_TABLE[(c ^ bytes[i]) & 0xff] ^ (c >>> 8);
  }
  return (c ^ 0xffffffff) >>> 0;
}

export function buildStoreZip(entries) {
  const localParts = [];
  const cdParts = [];
  let offset = 0;

  for (const { name, data } of entries) {
    const nameBytes = textEncoderUtf8.encode(name);
    const payload = data instanceof Uint8Array ? data : new Uint8Array(data);
    const crc = crc32(payload);

    const localHdr = new Uint8Array(30 + nameBytes.length);
    w32(localHdr, 0, 0x04034b50);
    w16(localHdr, 4, 20);
    w16(localHdr, 6, 0);
    w16(localHdr, 8, 0); // STORE
    w16(localHdr, 10, 0);
    w16(localHdr, 12, 0);
    w32(localHdr, 14, crc);
    w32(localHdr, 18, payload.length);
    w32(localHdr, 22, payload.length);
    w16(localHdr, 26, nameBytes.length);
    w16(localHdr, 28, 0);
    localHdr.set(nameBytes, 30);

    const cdHdr = new Uint8Array(46 + nameBytes.length);
    w32(cdHdr, 0, 0x02014b50);
    w16(cdHdr, 4, 20);
    w16(cdHdr, 6, 20);
    w16(cdHdr, 8, 0);
    w16(cdHdr, 10, 0);
    w16(cdHdr, 12, 0);
    w16(cdHdr, 14, 0);
    w32(cdHdr, 16, crc);
    w32(cdHdr, 20, payload.length);
    w32(cdHdr, 24, payload.length);
    w16(cdHdr, 28, nameBytes.length);
    w16(cdHdr, 30, 0);
    w16(cdHdr, 32, 0);
    w16(cdHdr, 34, 0);
    w16(cdHdr, 36, 0);
    w32(cdHdr, 38, 0);
    w32(cdHdr, 42, offset);
    cdHdr.set(nameBytes, 46);

    localParts.push(localHdr, payload);
    cdParts.push(cdHdr);
    offset += localHdr.length + payload.length;
  }

  let cdSize = 0;
  for (const p of cdParts) cdSize += p.length;

  const eocd = new Uint8Array(22);
  w32(eocd, 0, 0x06054b50);
  w16(eocd, 4, 0);
  w16(eocd, 6, 0);
  w16(eocd, 8, entries.length);
  w16(eocd, 10, entries.length);
  w32(eocd, 12, cdSize);
  w32(eocd, 16, offset);
  w16(eocd, 20, 0);

  const total = offset + cdSize + eocd.length;
  const result = new Uint8Array(total);
  let pos = 0;
  for (const p of localParts) {
    result.set(p, pos);
    pos += p.length;
  }
  for (const p of cdParts) {
    result.set(p, pos);
    pos += p.length;
  }
  result.set(eocd, pos);
  return result;
}
