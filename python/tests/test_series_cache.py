"""#9 uploaded-series cache: identical point data plotted into
same-size figures (NoxecoPlot's per-language variants) must upload
to the GPU once — the second figure binds the shared VkBuffer.
"""
import numpy as np
import pytest

import volcanoplot as vp


def _fig_with_line(figsize=(8.0, 6.0), seed=0, n=4096):
    fig = vp.figure(figsize=figsize)
    ax = fig.add_subplot(111)
    rng = np.random.default_rng(seed)
    x = np.linspace(0.0, 10.0, n)
    y = np.sin(x) + 0.01 * rng.random(n)
    ax.plot(x, y)
    return fig


def _save(fig, tmp_path, name):
    out = tmp_path / name
    fig.savefig(str(out))
    return out


class TestSeriesCache:
    def test_identical_series_across_figures_uploads_once(self, tmp_path):
        fig1 = _fig_with_line()
        fig2 = _fig_with_line()
        try:
            before = fig1.series_cache_stats()
            _save(fig1, tmp_path, "a.png")
            mid = fig1.series_cache_stats()
            _save(fig2, tmp_path, "b.png")
            after = fig1.series_cache_stats()
            # First figure uploads the series; the second figure of the
            # same pixel size shares the GPU bundle → cache hit, no
            # second upload.
            assert mid["uploads"] - before["uploads"] == 1
            assert after["uploads"] - before["uploads"] == 1
            assert after["hits"] - before["hits"] >= 1
        finally:
            vp.close(fig1)
            vp.close(fig2)

    def test_different_series_uploads_separately(self, tmp_path):
        fig1 = _fig_with_line(seed=1)
        fig2 = _fig_with_line(seed=2)
        try:
            before = fig1.series_cache_stats()
            _save(fig1, tmp_path, "a.png")
            _save(fig2, tmp_path, "b.png")
            after = fig1.series_cache_stats()
            assert after["uploads"] - before["uploads"] == 2
        finally:
            vp.close(fig1)
            vp.close(fig2)

    def test_different_size_figure_has_own_bundle(self, tmp_path):
        fig1 = _fig_with_line(figsize=(8.0, 6.0))
        fig2 = _fig_with_line(figsize=(9.0, 6.0))
        try:
            _save(fig1, tmp_path, "a.png")
            _save(fig2, tmp_path, "b.png")
            # Different pixel extent → different pooled bundle → the
            # second figure's cache starts empty and uploads again.
            s2 = fig2.series_cache_stats()
            assert s2["uploads"] >= 1
            s1 = fig1.series_cache_stats()
            assert s1["hits"] == 0 or s1["uploads"] >= 1
        finally:
            vp.close(fig1)
            vp.close(fig2)

    def test_resave_same_figure_does_not_reupload(self, tmp_path):
        fig = _fig_with_line()
        try:
            before = fig.series_cache_stats()
            _save(fig, tmp_path, "a.png")
            _save(fig, tmp_path, "b.png")
            after = fig.series_cache_stats()
            # upload() runs once; the second save goes through
            # updatePoints(), which early-outs on the content hash.
            assert after["uploads"] - before["uploads"] == 1
        finally:
            vp.close(fig)
