"""Tests for Figure.savefig_variants (single-render multi-variant export)."""
import os

import numpy as np
import pytest
from PIL import Image

import volcanoplot as vp


def _make_figure(vp):
    fig = vp.figure(figsize=(4, 3), dpi=100)
    ax = fig.add_axes()
    ax.plot([0, 1, 2, 3], [0, 1, 0, 1], color="red", linewidth=2)
    ax.scatter([0.5, 1.5, 2.5], [0.5, 0.25, 0.75], color="blue")
    ax.set_title("variants")
    return fig


def test_savefig_variants_cpu_formats_sizes(tmp_path):
    fig = _make_figure(vp)
    specs = [
        str(tmp_path / "main.png"),
        {"path": str(tmp_path / "main.jpg"), "quality": 85},
        {
            "path": str(tmp_path / "preview.jpg"),
            "scale": 0.125,
            "quality": 80,
            "filter": "lanczos",
            "backend": "cpu",
        },
        {"path": str(tmp_path / "half.png"), "scale": 0.5, "filter": "bicubic"},
        {"path": str(tmp_path / "explicit.png"), "width": 80},
        {
            "path": str(tmp_path / "override.dat"),
            "format": "bmp",
            "backend": "cpu",
        },
    ]
    results = fig.savefig_variants(specs, dpi=100)
    assert len(results) == len(specs)
    for r in results:
        assert r["ok"], r
        assert os.path.exists(r["path"])
        assert r["bytes"] > 0

    with Image.open(tmp_path / "main.png") as im:
        assert im.size == (400, 300)
        assert im.format == "PNG"
    with Image.open(tmp_path / "main.jpg") as im:
        assert im.size == (400, 300)
        assert im.format == "JPEG"
    with Image.open(tmp_path / "preview.jpg") as im:
        assert im.size == (50, 38)
        assert im.format == "JPEG"
    with Image.open(tmp_path / "half.png") as im:
        assert im.size == (200, 150)
    with Image.open(tmp_path / "explicit.png") as im:
        assert im.size == (80, 60)
    with open(tmp_path / "override.dat", "rb") as f:
        assert f.read(2) == b"BM"


def test_savefig_variants_gpu_vs_cpu_resize_bitexact(tmp_path):
    fig = _make_figure(vp)
    cpu_raw = tmp_path / "cpu.raw"
    gpu_raw = tmp_path / "gpu.raw"
    results = fig.savefig_variants(
        [
            {
                "path": str(cpu_raw),
                "scale": 0.37,
                "filter": "lanczos",
                "backend": "cpu",
            },
            {
                "path": str(gpu_raw),
                "scale": 0.37,
                "filter": "lanczos",
                "backend": "gpu",
            },
        ],
        dpi=100,
    )
    assert all(r["ok"] for r in results), results
    assert results[1]["used_gpu"]
    assert cpu_raw.read_bytes() == gpu_raw.read_bytes()


@pytest.mark.parametrize(
    "flt,pil_flt",
    [
        ("nearest", Image.NEAREST),
        ("box", Image.BOX),
        ("bilinear", Image.BILINEAR),
        ("hamming", Image.HAMMING),
        ("bicubic", Image.BICUBIC),
        ("lanczos", Image.LANCZOS),
    ],
)
def test_savefig_variants_resize_matches_pillow(
    tmp_path, flt, pil_flt
):
    """The separable resampler is bit-exact with Pillow's Resample.c."""
    fig = _make_figure(vp)
    scale = 0.37
    full = tmp_path / "full.png"
    scaled = tmp_path / "scaled.png"
    res = fig.savefig_variants(
        [
            {"path": str(full), "backend": "cpu"},
            {"path": str(scaled), "scale": scale, "filter": flt,
             "backend": "cpu"},
        ],
        dpi=100,
    )
    assert all(r["ok"] for r in res), res

    master = Image.open(full).convert("RGBA")
    w, h = master.size
    tw, th = int(round(w * scale)), int(round(h * scale))
    expected = np.asarray(master.resize((tw, th), pil_flt))
    actual = np.asarray(Image.open(scaled).convert("RGBA"))
    assert actual.shape == expected.shape
    np.testing.assert_array_equal(actual, expected)


@pytest.mark.parametrize(
    "flt", ["nearest", "box", "bilinear", "hamming", "bicubic", "lanczos"]
)
def test_savefig_variants_filters(tmp_path, flt):
    fig = _make_figure(vp)
    out = tmp_path / f"{flt}.png"
    res = fig.savefig_variants(
        [{"path": str(out), "scale": 0.5, "filter": flt}], dpi=100
    )
    assert res[0]["ok"], res[0]
    with Image.open(out) as im:
        assert im.size == (200, 150)


def test_savefig_variants_gpu_jpeg_and_preview(tmp_path):
    fig = _make_figure(vp)
    specs = [
        {"path": str(tmp_path / "main.png"), "backend": "gpu"},
        {"path": str(tmp_path / "main.jpg"), "quality": 85, "backend": "gpu"},
        {
            "path": str(tmp_path / "preview.jpg"),
            "scale": 0.125,
            "quality": 80,
            "filter": "lanczos",
            "backend": "gpu",
        },
    ]
    results = fig.savefig_variants(
        specs, dpi=100, metadata={"Title": "VariantTest"}
    )
    assert all(r["ok"] for r in results), results
    assert all(r["used_gpu"] for r in results), results

    with Image.open(tmp_path / "main.png") as im:
        ref = np.asarray(im.convert("RGB"), dtype=np.float32)
        assert im.size == (400, 300)
    with Image.open(tmp_path / "main.jpg") as im:
        gpu_jpg = np.asarray(im.convert("RGB"), dtype=np.float32)
        assert im.size == (400, 300)
        assert im.format == "JPEG"
    with Image.open(tmp_path / "preview.jpg") as im:
        assert im.size == (50, 38)
        assert im.format == "JPEG"

    # The compute-shader JPEG must be a plausible rendering of the PNG:
    # low mean error, non-trivial variance (not blank / black).
    mae = float(np.abs(ref - gpu_jpg).mean())
    assert mae < 12.0, f"GPU JPEG differs too much from PNG (MAE={mae})"
    assert float(gpu_jpg.std()) > 10.0

    # JPEG COM metadata marker carries the base metadata.
    data = (tmp_path / "main.jpg").read_bytes()
    assert b"Title=VariantTest" in data


def test_savefig_variants_single_dict_and_errors(tmp_path):
    fig = _make_figure(vp)
    out = tmp_path / "single.png"
    res = fig.savefig_variants({"path": str(out), "scale": 0.5}, dpi=100)
    assert len(res) == 1 and res[0]["ok"]

    with pytest.raises(ValueError):
        fig.savefig_variants([{"scale": 0.5}])
    with pytest.raises(ValueError):
        fig.savefig_variants([{"path": str(out), "filter": "nope"}])
    with pytest.raises(TypeError):
        fig.savefig_variants([{"path": str(out), "bogus": 1}])
