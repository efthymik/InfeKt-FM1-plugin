#!/usr/bin/env python3
# SPDX-License-Identifier: AGPL-3.0-only
"""Compare two interleaved float32 engine renders.

Usage: compare_f32.py A.f32 B.f32 [--quiet]

Exit 0 when the files are byte-identical.  Otherwise print the first
differing frame/channel, the maximum absolute difference and the number of
differing samples, then exit 1.
"""
import array
import hashlib
import math
import sys


def read(path):
    with open(path, "rb") as f:
        raw = f.read()
    a = array.array("f")
    if len(raw) % a.itemsize:
        raise SystemExit(f"{path}: length {len(raw)} is not a whole number of floats")
    a.frombytes(raw)
    return raw, a


def main(argv):
    if len(argv) < 3:
        raise SystemExit("usage: compare_f32.py A.f32 B.f32 [--quiet]")
    quiet = "--quiet" in argv[3:]
    ra, a = read(argv[1])
    rb, b = read(argv[2])
    ha = hashlib.sha256(ra).hexdigest()
    hb = hashlib.sha256(rb).hexdigest()
    if ra == rb:
        if not quiet:
            print(f"identical  {len(a) // 2} frames  sha256 {ha}")
        return 0

    n = min(len(a), len(b))
    first = -1
    maxdiff = 0.0
    ndiff = 0
    for i in range(n):
        if a[i] != b[i]:
            if first < 0:
                first = i
            ndiff += 1
            d = abs(float(a[i]) - float(b[i]))
            if not math.isfinite(d):
                d = float("inf")
            if d > maxdiff:
                maxdiff = d
    if first >= 0:
        frame, ch = divmod(first, 2)
        print(f"DIFFER  first frame {frame} channel {'LR'[ch]}  "
              f"a={a[first]!r} b={b[first]!r}")
    else:
        print("DIFFER  one file is a prefix of the other")
    print(f"        frames {len(a)//2} / {len(b)//2}  differing samples {ndiff}  "
          f"max |a-b| {maxdiff:.9g}")
    print(f"        sha256 {ha}")
    print(f"        sha256 {hb}")
    return 1


if __name__ == "__main__":
    sys.exit(main(sys.argv))
