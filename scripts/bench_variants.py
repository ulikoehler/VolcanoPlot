#!/usr/bin/env python3
"""Benchmark Figure.savefig_variants: CPU vs compute-shader variants.

Renders one figure once per call and emits PNG/JPEG/preview variants;
compares the CPU fallback path against the GPU compute-shader path
(separable resize + GPU PNG filtering + compute JPEG encoder).

Usage:
    PYTHONPATH=build/python python3 scripts/bench_variants.py [--dpi 250]
    PYTHONPATH=build/python python3 scripts/bench_variants.py --small
"""
import argparse
import os
import statistics
import tempfile
import time

import numpy as np
from PIL import Image

import volcanoplot as vp


def make_figure(w_in, h_in, dpi, title):
    fig = vp.figure(figsize=(w_in, h_in), dpi=dpi)
    ax = fig.add_axes()
    x = np.linspace(0, 10, 20000)
    y = np.sin(x) + 0.1 * np.sin(13 * x)
    ax.plot(x, y, color="red", linewidth=0.5)
    ax.scatter(x[::50], y[::50], color="blue", s=1)
    ax.set_title(title)
    return fig


def variant_specs(outdir, backend):
    return [
        {"path": os.path.join(outdir, "main.png"), "backend": backend},
        {
            "path": os.path.join(outdir, "main.jpg"),
            "quality": 85,
            "backend": backend,
        },
        {
            "path": os.path.join(outdir, "preview.jpg"),
            "scale": 0.125,
            "quality": 80,
            "filter": "lanczos",
            "backend": backend,
        },
    ]


def run_case(w_in, h_in, dpi, runs):
    label = f"{w_in:g}x{h_in:g}in@{dpi}dpi"
    fig = make_figure(w_in, h_in, dpi, label)
    dirs = {
        "cpu": tempfile.mkdtemp(prefix="vpvar-cpu-"),
        "gpu": tempfile.mkdtemp(prefix="vpvar-gpu-"),
    }
    # Warm up (shader compile / pipeline init) before timing.
    fig.savefig_variants(variant_specs(dirs["gpu"], "gpu"), dpi=dpi)

    times = {}
    results = {}
    for backend in ("cpu", "gpu"):
        samples = []
        for _ in range(runs):
            t = time.perf_counter()
            results[backend] = fig.savefig_variants(
                variant_specs(dirs[backend], backend), dpi=dpi
            )
            samples.append(time.perf_counter() - t)
        times[backend] = statistics.median(samples)
        assert all(r["ok"] for r in results[backend])
        assert all(r["used_gpu"] == (backend == "gpu") for r in results[backend])

    cpu_jpg = os.path.join(dirs["cpu"], "main.jpg")
    gpu_jpg = os.path.join(dirs["gpu"], "main.jpg")
    mae = float(
        np.abs(
            np.asarray(Image.open(cpu_jpg).convert("RGB"), dtype=np.float32)
            - np.asarray(Image.open(gpu_jpg).convert("RGB"), dtype=np.float32)
        ).mean()
    )
    speedup = times["cpu"] / times["gpu"] if times["gpu"] else float("inf")
    print(
        f"{label:24s} cpu={times['cpu'] * 1e3:7.1f} ms  "
        f"gpu={times['gpu'] * 1e3:7.1f} ms  speedup={speedup:5.2f}x  "
        f"cpu-vs-gpu JPEG MAE={mae:.2f}"
    )
    return times["cpu"], times["gpu"]


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("--dpi", type=int, default=250)
    p.add_argument("--small", action="store_true",
                   help="400x300 @100dpi quick check")
    p.add_argument("--runs", type=int, default=3)
    args = p.parse_args()
    if args.small:
        run_case(4, 3, 100, args.runs)
    else:
        run_case(20, 10, args.dpi, args.runs)


if __name__ == "__main__":
    main()
