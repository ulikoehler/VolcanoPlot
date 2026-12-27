#!/usr/bin/env python3
"""Benchmark vp_cop_radix_sort_f64 (GPU) vs numpy stable argsort (CPU).

Times three GPU variants per size:
  sort-only   — device-resident keys+payloads already uploaded
  up+sort     — host->device upload + sort (no readback)
  end-to-end  — upload + sort + download (sorted keys back to host)

CPU baseline is ``np.argsort(kind="stable")`` plus the payload gather —
the operation a CPU pipeline actually performs for timestamped rows.

Usage:
    PYTHONPATH=build/python python3 scripts/bench_radix_sort.py
    VOLCANO_CAPIPATH=/path/to/libvolcanocapi.so python3 scripts/bench_radix_sort.py
"""

import ctypes
import os
import sys
import time

import numpy as np

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
CAPIPATH = os.environ.get(
    "VOLCANO_CAPIPATH",
    os.path.join(ROOT, "build", "src", "capi", "libvolcanocapi.so"),
)

lib = ctypes.CDLL(CAPIPATH)

vp_context_create = lib.vp_context_create
vp_context_create.restype = ctypes.c_int
vp_context_create.argtypes = [ctypes.POINTER(ctypes.c_void_p), ctypes.c_uint32, ctypes.c_uint32]

vp_context_destroy = lib.vp_context_destroy
vp_context_destroy.argtypes = [ctypes.c_void_p]

vp_cbuf_create = lib.vp_cbuf_create
vp_cbuf_create.restype = ctypes.c_int
vp_cbuf_create.argtypes = [
    ctypes.c_void_p, ctypes.c_size_t, ctypes.c_int, ctypes.POINTER(ctypes.c_void_p)
]

vp_cbuf_write = lib.vp_cbuf_write
vp_cbuf_write.restype = ctypes.c_int
vp_cbuf_write.argtypes = [
    ctypes.c_void_p, ctypes.c_void_p, ctypes.c_size_t, ctypes.c_void_p, ctypes.c_size_t
]

vp_cbuf_read = lib.vp_cbuf_read
vp_cbuf_read.restype = ctypes.c_int
vp_cbuf_read.argtypes = [
    ctypes.c_void_p, ctypes.c_void_p, ctypes.c_size_t, ctypes.c_void_p, ctypes.c_size_t
]

vp_cbuf_destroy = lib.vp_cbuf_destroy
vp_cbuf_destroy.argtypes = [ctypes.c_void_p, ctypes.c_void_p]

vp_cop_radix_sort_f64 = lib.vp_cop_radix_sort_f64
vp_cop_radix_sort_f64.restype = ctypes.c_int
vp_cop_radix_sort_f64.argtypes = [
    ctypes.c_void_p, ctypes.c_void_p, ctypes.c_void_p, ctypes.c_size_t
]


def gpu_sort(ctx, keys, pay):
    """Returns (sort_only_s, up_sort_s, e2e_s) medians of `reps`."""
    n = keys.size
    kb = ctypes.c_void_p()
    pb = ctypes.c_void_p()
    assert vp_cbuf_create(ctx, n * 8, 1, ctypes.byref(kb)) == 0
    assert vp_cbuf_create(ctx, n * 4, 1, ctypes.byref(pb)) == 0
    try:
        vp_cbuf_write(ctx, kb, 0, keys.ctypes.data, n * 8)
        vp_cbuf_write(ctx, pb, 0, pay.ctypes.data, n * 4)

        def sort_only():
            assert vp_cop_radix_sort_f64(ctx, kb, pb, n) == 0

        sort_only()  # warmup

        t = []
        for _ in range(REPS):
            t0 = time.perf_counter()
            sort_only()
            t.append(time.perf_counter() - t0)
        sort_s = float(np.median(t))

        # Re-upload each rep for up+sort / e2e (upload cost included).
        t_up, t_e2e = [], []
        outk = np.empty(n, dtype=np.float64)
        for _ in range(REPS):
            t0 = time.perf_counter()
            vp_cbuf_write(ctx, kb, 0, keys.ctypes.data, n * 8)
            vp_cbuf_write(ctx, pb, 0, pay.ctypes.data, n * 4)
            assert vp_cop_radix_sort_f64(ctx, kb, pb, n) == 0
            t_up.append(time.perf_counter() - t0)
            vp_cbuf_read(ctx, kb, 0, outk.ctypes.data, n * 8)
            t_e2e.append(time.perf_counter() - t0)
        return sort_s, float(np.median(t_up)), float(np.median(t_e2e))
    finally:
        vp_cbuf_destroy(ctx, kb)
        vp_cbuf_destroy(ctx, pb)


def cpu_sort(keys, pay):
    idx = np.argsort(keys, kind="stable")
    return keys[idx], pay[idx]


def main():
    ctx = ctypes.c_void_p()
    if vp_context_create(ctypes.byref(ctx), 8, 8) != 0:
        print("no Vulkan device — GPU columns will show 'n/a'")
        ctx = None

    sizes = [100_000, 1_000_000, 10_000_000, 30_000_000]
    print(f"{'n':>12} | {'cpu argsort':>12} | {'gpu sort':>10} | {'gpu up+sort':>12} | {'gpu e2e':>10} | speedup(e2e)")
    print("-" * 90)
    rng = np.random.default_rng(42)
    for n in sizes:
        # Timestamp-like keys: ~1e12 magnitude, ms resolution + jitter.
        keys = (1.7e12 + rng.random(n) * 8.64e7 * 30).astype(np.float64)
        keys += rng.integers(0, 1000, n).astype(np.float64) * 1e-3
        pay = np.arange(n, dtype=np.uint32)

        t0 = time.perf_counter()
        cpu_sort(keys, pay)
        cpu_s = time.perf_counter() - t0

        if ctx:
            sort_s, up_s, e2e_s = gpu_sort(ctx, keys, pay)
            print(
                f"{n:>12} | {cpu_s*1e3:>10.1f} ms | {sort_s*1e3:>8.1f} ms | "
                f"{up_s*1e3:>10.1f} ms | {e2e_s*1e3:>8.1f} ms | {cpu_s/e2e_s:>6.1f}x"
            )
        else:
            print(f"{n:>12} | {cpu_s*1e3:>10.1f} ms | {'n/a':>10} | {'n/a':>12} | {'n/a':>10} |")

    if ctx:
        vp_context_destroy(ctx)


REPS = 5

if __name__ == "__main__":
    sys.exit(main())
