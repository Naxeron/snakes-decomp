#!/usr/bin/env python3
"""Unpack all 6r45-zz0*.pak archives into analysis/unpacked/."""
import glob
import os
import struct
import zlib

DECOMP_ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
ROOT = os.path.dirname(DECOMP_ROOT)


def unpack_pak(pak_path, out_root):
    d = open(pak_path, "rb").read()
    magic = d.index(b"NGDX")
    uncomp_size, = struct.unpack_from("<I", d, magic + 4)
    raw = zlib.decompress(d[magic + 8:])
    assert len(raw) == uncomp_size

    pak_name = os.path.splitext(os.path.basename(pak_path))[0]
    out_dir = os.path.join(out_root, pak_name)
    os.makedirs(out_dir, exist_ok=True)

    entries = []
    # Walk 32-byte entries starting at offset 0 until next_off == 0 or offset >= first name_off
    first_name_off = struct.unpack_from("<I", raw, 4)[0]
    off = 0
    while off + 32 <= first_name_off:
        name_len, name_off, unk0, file_size, file_off, unk1, prev_off, next_off = struct.unpack_from("<8I", raw, off)
        name = raw[name_off:name_off + name_len].rstrip(b"\x00").decode("latin-1")
        payload = raw[file_off:file_off + file_size]
        assert len(payload) == file_size
        # Sanitize any backslashes
        rel = name.replace("\\", "/")
        dst = os.path.join(out_dir, rel)
        os.makedirs(os.path.dirname(dst), exist_ok=True)
        open(dst, "wb").write(payload)
        entries.append((name, file_size, file_off))
        if next_off == 0 or next_off == off:
            break
        off = next_off
    print(f"{pak_name}: unpacked {len(entries)} files ({uncomp_size} bytes total)")
    by_ext = {}
    for name, sz, _ in entries:
        ext = os.path.splitext(name)[1].lower()
        by_ext.setdefault(ext, [0, 0])
        by_ext[ext][0] += 1
        by_ext[ext][1] += sz
    for ext, (cnt, sz) in sorted(by_ext.items()):
        print(f"  {ext or '(none)':8s}: {cnt:4d} files, {sz:7d} bytes")
    return entries


def main():
    out_root = os.path.join(ROOT, "analysis", "unpacked")
    all_entries = []
    for p in sorted(glob.glob(os.path.join(ROOT, "apps", "6r45_1", "6r45-zz*.pak"))):
        all_entries.extend((os.path.basename(p), *e) for e in unpack_pak(p, out_root))
    print(f"\nTotal unpacked: {len(all_entries)} files")


if __name__ == "__main__":
    main()
