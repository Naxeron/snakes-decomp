#!/usr/bin/env python3
"""Verify 100% bit-exact frame parity of decompiled C modules against Golden ARM Baseline."""
import glob
import hashlib
import json
import os
import subprocess
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
os.chdir(ROOT)


GOLDEN_WAV_MD5 = "023b28e82d09946bc12839eeebfcab7d"
GOLDEN_WAV_BYTES = 15757504


def main():
    baseline = json.load(open("analysis/golden_baseline.json"))
    for p in glob.glob("analysis/frame_*.ppm"):
        os.remove(p)
    wav_tmp = "analysis/.parity_test.wav"
    if os.path.exists(wav_tmp):
        os.remove(wav_tmp)

    res = subprocess.run(
        ["./build/snakes_recomp", "--headless", "1860", "--demo", "--software", "--dump-wav", wav_tmp],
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
    for path, expected_md5 in sorted(baseline.items()):
        if not os.path.exists(path):
            mismatched.append((path, "MISSING", expected_md5))
            continue
        got_md5 = hashlib.md5(open(path, "rb").read()).hexdigest()
        if got_md5 == expected_md5:
            matched += 1
        else:
            mismatched.append((path, got_md5, expected_md5))

    wav_ok = False
    wav_size = 0
    wav_md5 = "MISSING"
    if os.path.exists(wav_tmp):
        wav_data = open(wav_tmp, "rb").read()
        wav_size = len(wav_data)
        wav_md5 = hashlib.md5(wav_data).hexdigest()
        wav_ok = (wav_size == GOLDEN_WAV_BYTES and wav_md5 == GOLDEN_WAV_MD5)
        os.remove(wav_tmp)

    for p in glob.glob("analysis/frame_*.ppm"):
        os.remove(p)

    total = len(baseline)
    print(f"PARITY CHECK: {matched}/{total} frames BIT-EXACT match with Golden ARM Baseline!")
    if wav_ok:
        print(f"AUDIO CHECK:  {wav_size:,} bytes PCM WAV BIT-EXACT match ({wav_md5})!")
    else:
        print(f"AUDIO MISMATCH: got {wav_size:,} bytes md5={wav_md5} expected {GOLDEN_WAV_BYTES:,} bytes md5={GOLDEN_WAV_MD5}")
    if mismatched:
        print("FRAME MISMATCHES:")
        for path, got, exp in mismatched[:10]:
            print(f"  {path}: got={got} expected={exp}")
    if mismatched or not wav_ok:
        sys.exit(1)


if __name__ == "__main__":
    main()
