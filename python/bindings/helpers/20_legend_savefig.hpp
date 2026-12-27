// Helper module: 20_legend_savefig
#pragma once
#include "19_tick_params_legend.hpp"
namespace vpbind {
/// mpl `hatch=`/`edgecolor=`/`linewidth=` support for plot types that
/// don't render through the patch pipeline (bar/hist/fill/pie): adds a
/// hatch overlay (mpl: hatch color = resolved edgecolor — 'face' →
/// `hatchSrc` — falling back to hatch.color only when edge is 'none';
/// lw=0 so the edge itself doesn't stroke) plus an optional edge-stroke
/// overlay, both as PolyCollections clipped to the regions.
inline void addRegionOverlay(PyAxes& a,
                      std::vector<std::vector<plot::Point2D>> polys,
                      const py::kwargs& kw, plot::Color hatchSrc) {
    if (polys.empty()) return;
    auto get = [&](const char* k, const char* alt = nullptr)
        -> py::object {
        if (kw.contains(k)) return kw[k].cast<py::object>();
        if (alt && kw.contains(alt)) return kw[alt].cast<py::object>();
        return py::none();
    };
    auto hatch = get("hatch");
    auto ec = get("edgecolor", "edgecolors");
    auto lw = get("linewidth", "linewidths");
    auto ls = get("linestyle", "ls");
    if (!hatch.is_none() && !hatch.cast<std::string>().empty()) {
        plot::Color hc = hatchSrc;
        if (!ec.is_none()) {
            try {
                auto es = ec.cast<std::string>();
                if (es == "face") hc = hatchSrc;
                else if (es == "none") hc = plot::Color::black();
                else hc = parseColor(ec);
            } catch (...) {
                hc = parseColor(ec);  // sequence color spec
            }
        }
        auto c = std::make_unique<plot::PolyCollection>(polys);
        c->faceColors = {plot::Color{0, 0, 0, 0}};
        c->edgeColors = {hc};
        c->lineWidths = {0.0f};
        c->hatch = hatch.cast<std::string>();
        a.ax->addPlot(std::move(c));
    }
    if (!ec.is_none() || !lw.is_none()) {
        auto c = std::make_unique<plot::PolyCollection>(std::move(polys));
        c->faceColors = {plot::Color{0, 0, 0, 0}};
        c->edgeColors = {!ec.is_none() ? parseColor(ec)
                                      : plot::Color::black()};
        c->lineWidths = {!lw.is_none()
                             ? lw.cast<float>() * pt2px(*a.ax)
                             : 0.8f * pt2px(*a.ax)};
        if (!ls.is_none()) {
            auto l = plot::lineStyleFromString(ls.cast<std::string>());
            if (l) c->lineStyle = *l;
        }
        a.ax->addPlot(std::move(c));
    }
}
inline PyAxes wrapAxes(const std::shared_ptr<PyFigure>& fig, plot::Axes* ax) {
    if (!ax) throw std::runtime_error("add_axes failed");
    // mpl: adding an Axes to a figure makes it the figure's current
    // axes (_axstack), which gca()/plt functions operate on.
    fig->currentAx_ = ax;
    return {fig, ax};
}
/// mpl subplot reuse: `plt.subplot(111)`/`fig.add_subplot(111)` returns
/// the existing axes when one already occupies the same grid cell with
/// the same projection (no kwargs → same axes again).
inline PyAxes subplotAt(const std::shared_ptr<PyFigure>& f,
                 uint32_t nrows, uint32_t ncols,
                 uint32_t r, uint32_t c,
                 const std::string& projName,
                 uint32_t rowSpan = 1, uint32_t colSpan = 1) {
    const auto proj = projName.empty()
        ? plot::ProjectionKind::Rectilinear
        : plot::Projection::parse(projName).kind;
    for (auto* ax : f->fig().allAxes()) {
        const auto& ss = ax->subplotSpec();
        if (!ss || !ss->grid) continue;
        if (ss->grid->rows() == nrows && ss->grid->cols() == ncols &&
            ss->row == r && ss->col == c && ss->rowSpan == rowSpan &&
            ss->colSpan == colSpan && ax->projection().kind == proj) {
            f->currentAx_ = ax;
            return {f, ax};
        }
    }
    auto* ax = f->fig().subplot2grid({nrows, ncols}, {r, c},
                                     rowSpan, colSpan);
    if (!projName.empty()) ax->setProjection(projName);
    return wrapAxes(f, ax);
}
/// mpl `markevery` — accepts None, int, float, (int,int), (float,float),
/// or a list of point indices.
inline void applyMarkevery(plot::Series2D& s, const py::object& me) {
    if (me.is_none()) return;
    if (py::isinstance<py::int_>(me)) {
        s.setMarkevery(me.cast<int>());
        return;
    }
    if (py::isinstance<py::float_>(me)) {
        s.setMarkevery(me.cast<double>());
        return;
    }
    if (py::isinstance<py::sequence>(me)) {
        auto seq = py::reinterpret_borrow<py::sequence>(me);
        if (py::len(seq) == 2 &&
            py::isinstance<py::int_>(seq[0]) &&
            py::isinstance<py::int_>(seq[1])) {
            s.setMarkevery(seq[0].cast<int>(), seq[1].cast<int>());
            return;
        }
        if (py::len(seq) == 2 &&
            py::isinstance<py::float_>(seq[0]) &&
            py::isinstance<py::float_>(seq[1])) {
            s.setMarkevery(seq[0].cast<double>(), seq[1].cast<double>());
            return;
        }
        std::vector<int> idx;
        for (auto item : seq) idx.push_back(item.cast<int>());
        s.setMarkevery(std::move(idx));
        return;
    }
    throw std::invalid_argument("unrecognized markevery spec");
}
inline PyLine2D axesPlot(PyAxes& a, const py::object& x, const py::object& y,
                  const py::object& fmt, const py::object& color,
                  float linewidth, const py::object& marker,
                  const py::object& linestyle, float markersize,
                  float alpha, const std::string& label,
                  const py::object& markevery,
                  const py::object& transform,
                  const py::object& pathEffects) {
    // mpl `plot(x, y, [fmt])` — datetime64 inputs install date
    // converters. `fmt` is the mpl format string ("ro--"); explicit
    // kwargs (color, marker, linestyle, ...) override it.
    bool xDate = false, yDate = false;
    auto xv = toFloatsUnits(x, a, true, &xDate);
    auto yv = toFloatsUnits(y, a, false, &yDate);
    if (xDate) a.ax->xaxis_date();
    if (yDate) a.ax->yaxis_date();
    auto s = makeSeries(xv, yv);
    if (!fmt.is_none()) {
        auto fs = fmt.cast<std::string>();
        if (!fs.empty()) applyFmt(s, fs);
    }
    if (auto c = parseColor(color); c.a > 0) s.color = c;
    if (!marker.is_none() &&
        !s.setMarker(marker.cast<std::string>()))
        throw std::invalid_argument("unrecognized marker spec");
    if (!linestyle.is_none()) {
        auto ls = plot::lineStyleFromString(linestyle.cast<std::string>());
        if (!ls)
            throw std::invalid_argument("unrecognized linestyle spec");
        s.lineStyle = *ls;
    }
    const float p2x = pt2px(*a.ax);
    if (markersize > 0.0f) s.size = markersize;  // points (mpl)
    else s.size = 6.0f;  // mpl rcParam lines.markersize = 6pt
    s.label = label;
    // Series2D.lineWidth is in points (mpl linewidth) — the plot
    // classes convert to px at render time, so no scaling here.
    s.lineWidth = linewidth;
    applyMarkevery(s, markevery);
    auto* lp = static_cast<plot::LinePlot*>(
        a.ax->addPlot(std::make_unique<plot::LinePlot>(std::move(s))));
    if (alpha >= 0.0f) lp->series().color.a *= alpha;
    if (!transform.is_none())
        lp->transform =
            transform.cast<std::shared_ptr<plot::Transform>>();
    if (!pathEffects.is_none())
        lp->pathEffects = toPathEffects(pathEffects);
    return {a.owner, a.ax, lp};
}
/// mpl scatter `c` disambiguation: a color spec (string, (r,g,b[,a])
/// tuple), a list of per-point colors, or a scalar array to colormap.
enum class CKind { None, Color, Colors, Values };
struct CSplit { CKind kind = CKind::None; std::vector<float> vals;
                std::vector<plot::Color> cols; plot::Color single; };
inline CSplit splitCArg(const py::object& c, size_t npts) {
    CSplit out;
    if (c.is_none()) return out;
    if (py::isinstance<py::str>(c)) {
        out.kind = CKind::Color;
        out.single = parseColor(c);
        return out;
    }
    if (!py::isinstance<py::sequence>(c)) {
        out.kind = CKind::Color;
        out.single = parseColor(c);
        return out;
    }
    auto seq = py::reinterpret_borrow<py::sequence>(c);
    size_t n = py::len(seq);
    if (n == 0) { out.kind = CKind::Color; out.single = parseColor(c); return out; }
    auto first = py::reinterpret_borrow<py::object>(seq[py::int_(0)]);
    // A sequence of sequences/str → per-point colors.
    if (py::isinstance<py::sequence>(first) ||
        py::isinstance<py::str>(first)) {
        out.kind = CKind::Colors;
        for (auto item : seq)
            out.cols.push_back(
                parseColor(py::reinterpret_borrow<py::object>(item)));
        return out;
    }
    // Numeric sequence: (r,g,b[,a]) color when length is 3/4 and it
    // doesn't match the point count, else scalar values to colormap.
    if ((n == 3 || n == 4) && n != npts) {
        out.kind = CKind::Color;
        out.single = parseColor(c);
        return out;
    }
    out.kind = CKind::Values;
    out.vals = toFloats(c);
    return out;
}
/// mpl scatter — x, y, s (pt², scalar or array), c (color spec, list of
/// colors, or scalar array colormapped via cmap+norm).
inline PyCollection axesScatter(PyAxes& a, const py::object& x,
                         const py::object& y, const py::object& s,
                         const py::object& c, const py::object& marker,
                         const py::object& cmap, const py::object& norm,
                         const py::object& vmin, const py::object& vmax,
                         const py::object& alpha, const py::object& linewidths,
                         const py::object& edgecolors,
                         const py::object& color,
                         const std::string& label,
                         const py::object& transform,
                         const py::object& pathEffects) {
    bool xDate = false, yDate = false;
    auto xv = toFloatsUnits(x, a, true, &xDate);
    auto yv = toFloatsUnits(y, a, false, &yDate);
    if (xDate) a.ax->xaxis_date();
    if (yDate) a.ax->yaxis_date();
    auto ser = makeSeries(xv, yv);
    const size_t npts = ser.points.size();
    const float dpi = a.ax->figure() ? a.ax->figure()->dpi() : 100.0f;
    const float pt2px = dpi / 72.0f;
    // mpl s: marker area in pt² → diameter px = sqrt(s)·dpi/72.
    // Scalar or per-point array; default = rcParams markersize² = 36.
    auto sp = std::make_unique<plot::ScatterPlot>(std::move(ser));
    auto* spp = sp.get();
    // Series2D.size / sizes_ are in points (mpl markersize units):
    // scatter s is a marker AREA in pt², so the diameter is sqrt(s)
    // points — the plot classes convert to px at render time.
    if (s.is_none()) {
        spp->series().size = 6.0f;
    } else if (py::isinstance<py::sequence>(s) &&
               !py::isinstance<py::str>(s)) {
        std::vector<float> sz;
        sz.reserve(py::len(py::reinterpret_borrow<py::sequence>(s)));
        for (auto item : py::reinterpret_borrow<py::sequence>(s))
            sz.push_back(std::sqrt(
                std::max(py::reinterpret_borrow<py::object>(item)
                             .cast<float>(), 0.0f)));
        spp->sizes_ = std::move(sz);
    } else {
        spp->series().size =
            std::sqrt(std::max(s.cast<float>(), 0.0f));
    }
    // mpl: `color` is a deprecated alias of `c`; c wins when both given.
    auto cs = splitCArg(!c.is_none() ? c : color, npts);
    switch (cs.kind) {
    case CKind::Color:
        if (cs.single.a > 0) spp->series().color = cs.single;
        break;
    case CKind::Colors:
        spp->colors_ = std::move(cs.cols);
        break;
    case CKind::Values:
        spp->array_ = std::move(cs.vals);
        break;
    case CKind::None:
        break;
    }
    if (!marker.is_none() &&
        !spp->series().setMarker(marker.cast<std::string>()))
        throw std::invalid_argument("unknown marker");
    if (!cmap.is_none()) spp->setCmap(cmapArg(cmap));
    if (auto n = normArg(norm); n) spp->setNorm(std::move(n));
    if (!vmin.is_none() || !vmax.is_none())
        spp->setClim(vmin.is_none() ? std::optional<float>{}
                                    : std::optional{vmin.cast<float>()},
                     vmax.is_none() ? std::optional<float>{}
                                    : std::optional{vmax.cast<float>()});
    if (!alpha.is_none()) spp->series().alpha = alpha.cast<float>();
    if (!linewidths.is_none()) {
        // mpl linewidths: scalar (pt) or first element of a sequence.
        float lw;
        if (py::isinstance<py::sequence>(linewidths) &&
            !py::isinstance<py::str>(linewidths)) {
            auto seq = py::reinterpret_borrow<py::sequence>(linewidths);
            lw = py::len(seq) > 0
                     ? py::reinterpret_borrow<py::object>(seq[py::int_(0)])
                           .cast<float>()
                     : 1.0f;
        } else {
            lw = linewidths.cast<float>();
        }
        // markerEdgeWidth is in points (converted at render time).
        spp->series().markerEdgeWidth = lw;
    }
    if (!edgecolors.is_none()) {
        if (py::isinstance<py::str>(edgecolors)) {
            auto e = edgecolors.cast<std::string>();
            if (e == "face") spp->series().markerEdgeColor.reset();
            else if (e == "none" || e == "None")
                spp->series().markerEdgeColor = plot::Color::transparent();
            else spp->series().markerEdgeColor = parseColor(edgecolors);
        } else {
            spp->series().markerEdgeColor = parseColor(edgecolors);
        }
    }
    spp->series().label = label;
    if (!transform.is_none())
        spp->transform =
            transform.cast<std::shared_ptr<plot::Transform>>();
    if (!pathEffects.is_none())
        spp->pathEffects = toPathEffects(pathEffects);
    return {a.owner, a.ax, static_cast<plot::ScatterPlot*>(
                         a.ax->addPlot(std::move(sp)))};
}
// --- 3D helpers ---------------------------------------------------------
// 3D plots share the axes' camera. Each plot holds its own Camera3D copy;
// `view_init`/`set_zlim` update every camera3D() plot on the axes.

/// Pending view angles for axes with no 3D plots yet (view_init before
/// the first plot3d). Keyed by Axes* (owned by the figure).
inline std::unordered_map<plot::Axes*, std::array<float, 3>> gView3d;
} // namespace vpbind
