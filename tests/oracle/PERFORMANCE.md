# Performance check

`bench_engine.c` renders one engine instance offline with host BPM set each
block.  Build it three ways:

- `-DBENCH_BASELINE` against the pre-port plugin engine (`f59b2f0`),
- the default against the final plugin engine,
- `-DBENCH_UPSTREAM` against the read-only upstream 1.26 sources.

All builds use the same flags (`-O2 -ffp-contract=off -fno-fast-math`),
`SY_MAX_VOICES=128`, `SY_DELAY_FRAMES=32768`, `SY_UNI_CAP`,
`HYB_RV_BITS=32`, and `SY_OSC_CLEAN=0` where the engine supports it.

The measurements below are one development machine (x86-64, GCC); the relative
figures are the gate, not the absolute numbers.

| Case | Baseline 1.19.5 | Final 1.26 | Upstream 1.26 |
|---|---:|---:|---:|
| `rv_shimmer`, note on, 4000 blocks | ~8.30 µs/block | ~8.23 µs/block | ~8.03 µs/block |
| `chord_unison`, note on, 2000 blocks | ~17.77 µs/block | ~17.97 µs/block | ~16.80 µs/block |
| `dist9`, note on, 4000 blocks | ~4.78 µs/block | ~4.75 µs/block | ~4.79 µs/block |
| `init`, note on, 2000 blocks | ~5.58 µs/block | ~5.60 µs/block | ~5.61 µs/block |
| `rv_shimmer`, idle, 4000 blocks | ~2.18 µs/block | ~0.68 µs/block | ~0.72 µs/block |
| `dist9`, idle, 4000 blocks | ~1.45 µs/block | ~0.83 µs/block | ~0.84 µs/block |

The final engine is within a few percent of the baseline on active patches and
the same as upstream 1.26 within measurement noise; the 1.26 rest path makes
the reverb/shimmer and rate-reducer idle cases substantially cheaper.  The
64-instance interleaved test and the 32-instance/16-thread concurrent test run
in the same budget as before.
