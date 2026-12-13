# Performance check

`bench_engine.c` renders one engine instance offline with the host BPM set each
block. It is a relative regression check, not an absolute benchmark: compare
builds on the same machine.

Build it two ways with the same compiler and flags:

- the default against the current plugin engine,
- `-DBENCH_UPSTREAM` against the read-only upstream 1.26 sources.

Use `-O2 -ffp-contract=off -fno-fast-math`, `SY_MAX_VOICES=128`,
`SY_DELAY_FRAMES=32768`, `SY_UNI_CAP`, `HYB_RV_BITS=32`, and
`SY_OSC_CLEAN=0` where the engine supports it. For the current plugin engine:

```sh
cc -O2 -std=c99 -ffp-contract=off -fno-fast-math -fno-math-errno \
  -DSY_MAX_VOICES=128 -DSY_DELAY_FRAMES=32768 -DSY_UNI_CAP \
  -DHYB_RV_BITS=32 -DSY_OSC_CLEAN=0 -I src/engine \
  -o build/bench_plugin tests/oracle/bench_engine.c src/engine/*.c -lm
```

Run a case with a 256-byte patch, block count, note flag (`1` = note-on,
`0` = idle) and BPM:

```sh
./build/bench_plugin patch.syx 2000 1 120
```

Compare `ns/block` for the same patch and arguments across the two builds.
Useful cases are `rv_shimmer` (note-on and idle), `chord_unison`, `dist9`
(note-on and idle) and `init`. The gate is relative: the current engine
matches the upstream 1.26 engine within measurement noise on active patches,
and does not increase idle cost. Absolute numbers depend on the machine and
are not kept in this file.
