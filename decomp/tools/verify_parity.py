#!/usr/bin/env python3
"""Verify 100% bit-exact frame and PCM audio parity of decomp/ against the Golden ARM Baseline."""
import argparse
import hashlib
import json
import os
import subprocess
import sys
import tempfile

DECOMP_ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
REPO_ROOT = os.path.dirname(DECOMP_ROOT)

GOLDEN_WAV_MD5 = "c45c1b8d0495c7cbd745f47042446bef"
GOLDEN_WAV_BYTES = 1429292


def find_binary(explicit_bin):
    if explicit_bin:
        return explicit_bin
    candidates = [
        os.path.join(DECOMP_ROOT, "build", "snakes_decomp"),
        os.path.join(DECOMP_ROOT, "build", "Release", "snakes_decomp.exe"),
        os.path.join(REPO_ROOT, "build-decomp", "snakes_decomp"),
        os.path.join(REPO_ROOT, "build-decomp", "Release", "snakes_decomp.exe"),
    ]
    for path in candidates:
        if os.path.isfile(path):
            return path
    return candidates[0]


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("--bin", help="Path to snakes_decomp binary")
    ap.add_argument("--app-dir", default=os.path.join(REPO_ROOT, "apps", "6r45_1"),
                    help="Path to original 6r45_1 game directory")
    args = ap.parse_args()

    binary = find_binary(args.bin)
    if not os.path.isfile(binary):
        print(f"FAIL: snakes_decomp binary not found at {binary}")
        print("Build it first: cmake -S decomp -B decomp/build -G Ninja && cmake --build decomp/build")
        sys.exit(1)

    baseline = json.load(open(os.path.join(DECOMP_ROOT, "golden_baseline.json")))

    with tempfile.TemporaryDirectory(prefix="snakes_parity_") as tmp:
        dump_dir = os.path.join(tmp, "frames")
        save_dir = os.path.join(tmp, "saves")
        wav_tmp = os.path.join(tmp, "parity.wav")
        os.makedirs(dump_dir, exist_ok=True)
        os.makedirs(save_dir, exist_ok=True)

        res = subprocess.run(
            [
                binary,
                "--app-dir", args.app_dir,
                "--save-dir", save_dir,
                "--dump-dir", dump_dir,
                "--headless", "1860",
                "--demo",
                "--dump-wav", wav_tmp,
            ],
            stdout=subprocess.DEVNULL,
            stderr=subprocess.PIPE,
            text=True,
        )
        if res.returncode != 0:
            print(f"FAIL: binary exited with code {res.returncode}")
            print(res.stderr[-1000:])
            sys.exit(1)

        matched = 0
        mismatched = []
        for key, expected_md5 in sorted(baseline.items()):
            fname = os.path.basename(key)
            fpath = os.path.join(dump_dir, fname)
            if not os.path.exists(fpath):
                mismatched.append((fname, "MISSING", expected_md5))
                continue
            got_md5 = hashlib.md5(open(fpath, "rb").read()).hexdigest()
            if got_md5 == expected_md5:
                matched += 1
            else:
                mismatched.append((fname, got_md5, expected_md5))

        wav_ok = False
        wav_size = 0
        wav_md5 = "MISSING"
        if os.path.exists(wav_tmp):
            wav_data = open(wav_tmp, "rb").read()
            wav_size = len(wav_data)
            wav_md5 = hashlib.md5(wav_data).hexdigest()
            wav_ok = (wav_size == GOLDEN_WAV_BYTES and wav_md5 == GOLDEN_WAV_MD5)

    total = len(baseline)
    print(f"PARITY CHECK: {matched}/{total} frames BIT-EXACT match with Golden ARM Baseline!")
    if wav_ok:
        print(f"AUDIO CHECK:  {wav_size:,} bytes PCM WAV BIT-EXACT match ({wav_md5})!")
    else:
        print(f"AUDIO MISMATCH: got {wav_size:,} bytes md5={wav_md5} expected {GOLDEN_WAV_BYTES:,} bytes md5={GOLDEN_WAV_MD5}")
    if mismatched:
        print("FRAME MISMATCHES:")
        for fname, got, exp in mismatched[:10]:
            print(f"  {fname}: got={got} expected={exp}")
    if mismatched or not wav_ok:
        sys.exit(1)


if __name__ == "__main__":
    main()
