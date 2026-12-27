# Matplotlib Migration Guide

VolcanoPlot mirrors the matplotlib API surface: same method names, same
keyword arguments, same `rcParams` keys, same layout/tick/legend semantics.
For most scripts the migration is a one-line import change plus a small
number of substitutions listed below.

## Imports

```python
# matplotlib
import matplotlib
matplotlib.use("Agg")
import matplotlib.pyplot as plt
from matplotlib import cm, colors, ticker, dates, mlab

# VolcanoPlot — everything lives in one extension module
import volcanoplot as vp
# pyplot-style functions are module-level: vp.plot, vp.subplots, ...
```

There is no backend switch: rendering is always offscreen unless you
explicitly create a `Screen`/windowed figure. `plt.show()` is a no-op —
use `vp.savefig(...)` or `fig.savefig(...)`.

## Figures and axes

| matplotlib | VolcanoPlot |
|------------|-------------|
| `plt.figure(figsize=(6,4), dpi=150)` | `vp.figure(figsize=(6,4), dpi=150)` |
| `plt.subplots(2, 2)` | `vp.subplots(2, 2)` → `(fig, axs)` |
| `fig, ax = plt.subplots()` | identical |
| `fig.add_subplot(111)` / `fig.add_axes([...])` | `fig.add_subplot(...)` / `fig.add_axes(...)` |
| `plt.gcf()` / `plt.gca()` | `vp.gcf()` / `vp.gca()` |
| `plt.clf()` / `plt.cla()` / `plt.close()` | `vp.clf()` / `vp.cla()` / `vp.close()` |
| `plt.tight_layout()` | `vp.tight_layout()` |
| `constrained_layout` via `layout=` | `vp.figure(layout="constrained")` |

`vp.subplots` accepts `sharex`/`sharey` (`True`, `"col"`, `"row"`, or an
Axes), `subplot_kw`, and `gridspec_kw` like matplotlib.

## Plotting calls

All `Axes` methods exist with matplotlib names and signatures, and the
common ones are also forwarded at module level (`vp.plot`, `vp.scatter`,
`vp.hist`, `vp.bar`, ...):

```python
fig, ax = vp.subplots()
ax.plot(x, y, label="signal", color="C0", lw=1.5)
ax.scatter(x, y, c=z, cmap="viridis", s=20)
ax.hist(data, bins=30, density=True)
ax.bar(labels, values)
ax.imshow(img, extent=[...], origin="lower")
ax.contourf(X, Y, Z, levels=10)
ax.errorbar(x, y, yerr=e, fmt="o")
ax.fill_between(x, y1, y2, alpha=0.3)
ax.legend()
ax.set_xlabel("time [s]"); ax.set_ylabel("voltage [V]")
fig.savefig("out.png", dpi=200, bbox_inches="tight")
```

Differences to be aware of:

- **Data inputs** — lists, tuples, numpy arrays, pandas Series, and
  datetime values are all accepted. numpy datetime64 / pandas
  Timestamps are converted to the internal date unit automatically.
- **NaN handling** — NaN values break lines and are masked in fills
  natively; no need to pre-filter.
- **`fmt` strings** — supported for `plot`/`errorbar`/`scatter`
  (`"ro--"`, `"^"`, ...).
- **Colormaps** — `vp.cm` mirrors `matplotlib.cm`; `plt.viridis()`-style
  module-level shortcuts exist (`vp.viridis()`, `vp.plasma()`, ...).

## Saving figures

```python
fig.savefig("out.png")                       # PNG
fig.savefig("out.pdf") / ("out.svg") / ("out.eps")   # vector
fig.savefig("out.webp")
fig.savefig_variants([                        # one render, many encodes
    {"path": "main.png", "format": "png"},
    {"path": "main.jpg", "format": "jpeg", "quality": 85},
    {"path": "preview.jpg", "format": "jpeg",
     "scale": 0.125, "quality": 85},
])
```

`savefig` accepts `dpi`, `format`, `transparent`, `bbox_inches`
(`"tight"` supported), `pad_inches`, `facecolor`/`edgecolor`, and
`metadata` like matplotlib. `savefig_variants` is a VolcanoPlot
extension with no matplotlib equivalent — it renders the figure once
and emits every variant from the same framebuffer (no PNG re-decode).

## Styling / rcParams

`vp.rcParams` is a dict-like object supporting the matplotlib keys
(`figure.figsize`, `figure.dpi`, `axes.grid`, `font.size`, `axes.prop_cycle`,
`image.cmap`, `text.usetex`, ...). `vp.style.use("ggplot")`-style helpers
exist under `vp.style` for the bundled stylesheets.

## Submodules

| matplotlib | VolcanoPlot |
|------------|-------------|
| `matplotlib.tri` | `vp.tri` |
| `matplotlib.colorbar` | `vp.colorbar` |
| `matplotlib.collections` | `vp.collections` |
| `matplotlib.patches` | `vp.patches` |
| `matplotlib.dates` | `vp.dates` |
| `matplotlib.ticker` | `vp.ticker` |
| `matplotlib.units` | `vp.units` |
| `matplotlib.font_manager` | `vp.font_manager` |

## Known gaps

- `plt.ion()`/interactive backends — screen mode exists in C++
  (`volcano_screen`) but the Python module is headless-only.
- `text.usetex` — real LaTeX is not supported; the mathtext subset
  covers `$...$` expressions.
- Some rarely used artists/handlers (`handler_map` custom legend
  handlers) are not yet implemented — see the open parity issue.
- 3D (`projection="3d"`) is supported for the common plot types;
  exotic 3D artists may differ.
