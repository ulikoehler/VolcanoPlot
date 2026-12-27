// Helper module: 16_marker_spec
#pragma once
#include "15_hatch_layout.hpp"
namespace vpbind {
/// Parse mpl marker specs: chars, ints 0-11 (tick/caret), tuples
/// (numsides, style, angle), Path/vertex sequences, MarkerStyle.
inline void markerStyleSet(PyMarkerStyle& ms, const py::object& marker) {
    if (py::isinstance<PyMarkerStyle>(marker)) {
        auto src = marker.cast<PyMarkerStyle>();
        ms = src;
        return;
    }
    ms.spec = marker;
    ms.style = plot::MarkerStyle::None;
    ms.customPath.reset();
    ms.numsides = 5;
    ms.angle = 0.0f;
    auto applyDefaults = [&] {
        // mpl _set_* reset joinstyle/snap_threshold per marker kind.
        auto spec = mplMarkerSpec(ms);
        ms.joinstyle = spec.join;
        ms.snap = spec.snap;
    };
    if (marker.is_none()) {
        ms.spec = py::str("None");
        applyDefaults();
        return;
    }
    if (py::isinstance<plot::Path>(marker)) {
        ms.customPath = marker.cast<plot::Path>();
        applyDefaults();
        return;
    }
    if (py::isinstance<py::str>(marker)) {
        auto s = marker.cast<std::string>();
        if (s.empty() || s == "None" || s == "none" || s == " " ||
            s == "nothing") {
            applyDefaults();
            return;  // mpl 'nothing' markers
        }
        if (s.size() == 1) {
            if (auto m = plot::markerFromChar(s[0])) {
                ms.style = *m;
                applyDefaults();
                return;
            }
        }
        throw std::invalid_argument(
            std::format("Unrecognized marker style '{}'", s));
    }
    if (py::isinstance<py::int_>(marker)) {
        int v = marker.cast<int>();
        if (v < 0 || v > 11)
            throw std::invalid_argument(
                std::format("Unrecognized marker style {}", v));
        ms.style = static_cast<plot::MarkerStyle>(
            int(plot::MarkerStyle::TickLeft) + v);
        applyDefaults();
        return;
    }
    if (py::isinstance<py::tuple>(marker)) {
        auto t = marker.cast<py::tuple>();
        if (t.size() < 2)
            throw std::invalid_argument(
                "marker tuple must be (numsides, style[, angle])");
        ms.numsides = t[0].cast<int>();
        int kind = t[1].cast<int>();
        ms.angle = t.size() > 2 ? t[2].cast<float>() : 0.0f;
        switch (kind) {
        case 0: ms.style = plot::MarkerStyle::Polygon; break;
        case 1: ms.style = plot::MarkerStyle::StarN; break;
        case 2: ms.style = plot::MarkerStyle::AsteriskN; break;
        default:
            // mpl only accepts symstyle 0..2.
            throw std::invalid_argument(
                std::format("Unexpected tuple marker: {}",
                            py::str(marker).cast<std::string>()));
        }
        applyDefaults();
        return;
    }
    // mpl accepts vertex lists (implicit Path).
    if (PySequence_Check(marker.ptr())) {
        auto verts = marker.cast<
            std::vector<std::pair<float, float>>>();
        plot::Path p;
        for (auto& [x, y] : verts) p.lineTo({x, y});
        if (!p.codes.empty()) p.codes[0] = plot::Path::MoveTo;
        ms.customPath = std::move(p);
        applyDefaults();
        return;
    }
    throw std::invalid_argument(
        "Unrecognized marker style");
}
/// mpl UniformTriRefiner._refine_triangulation_once semantics:
/// each triangle splits into 4 children at edge-midpoint nodes
/// (recursed `subdiv` times). Returns the refined triangulation plus,
/// for each refined node, the index of the *original* triangle
/// containing it (mpl `found_index`). Masked triangles split too,
/// children inheriting the parent mask bit.
inline std::pair<std::shared_ptr<PyTriangulation>, std::vector<int>>
refineTri(const PyTriangulation& src, int subdiv) {
    if (subdiv < 0)
        throw std::invalid_argument("subdiv must be a positive integer");
    PyTriangulation cur = src;
    // Seed per-node ancestor with a containing original triangle
    // (mpl found_index indexes the masked_triangles table).
    std::vector<int> anc(cur.x.size());
    for (size_t i = 0; i < cur.x.size(); ++i) {
        int ti = src.find(cur.x[i], cur.y[i]);
        anc[i] = ti >= 0 ? ti : 0;
    }
    // Per-triangle ancestor (index into the original masked table).
    std::vector<int> triAnc(cur.tris.size());
    {
        // cur.tris may include masked triangles; map each triangle to
        // its own masked index (unmasked position).
        int k = 0;
        for (size_t i = 0; i < cur.tris.size(); ++i) {
            bool m = !cur.mask.empty() && cur.mask[i];
            triAnc[i] = m ? -1 : k;
            if (!m) ++k;
        }
    }
    for (int level = 0; level < subdiv; ++level) {
        const auto ts = cur.tris;
        PyTriangulation next;
        next.x = cur.x;
        next.y = cur.y;
        std::vector<int> nextAnc = anc;
        std::vector<int> nextTriAnc;
        nextTriAnc.reserve(ts.size() * 4);
        std::map<std::pair<uint32_t, uint32_t>, uint32_t> mid;
        auto midpoint = [&](uint32_t p, uint32_t q,
                            int parentAnc) -> uint32_t {
            auto key = std::minmax(p, q);
            auto [it, fresh] = mid.emplace(key, uint32_t(next.x.size()));
            if (!fresh) return it->second;
            next.x.push_back((cur.x[p] + cur.x[q]) * 0.5f);
            next.y.push_back((cur.y[p] + cur.y[q]) * 0.5f);
            nextAnc.push_back(parentAnc);
            return it->second;
        };
        next.tris.reserve(ts.size() * 4);
        next.mask.reserve(ts.size() * 4);
        for (size_t i = 0; i < ts.size(); ++i) {
            auto& t = ts[i];
            uint32_t mab = midpoint(t.a, t.b, triAnc[i]);
            uint32_t mbc = midpoint(t.b, t.c, triAnc[i]);
            uint32_t mca = midpoint(t.c, t.a, triAnc[i]);
            next.tris.push_back({t.a, mab, mca});
            next.tris.push_back({mab, t.b, mbc});
            next.tris.push_back({mca, mbc, t.c});
            next.tris.push_back({mab, mbc, mca});
            for (int k = 0; k < 4; ++k)
                nextTriAnc.push_back(triAnc[i]);
            if (!cur.mask.empty())
                for (int k = 0; k < 4; ++k)
                    next.mask.push_back(cur.mask[i]);
        }
        cur = std::move(next);
        anc = std::move(nextAnc);
        triAnc = std::move(nextTriAnc);
    }
    return {std::make_shared<PyTriangulation>(std::move(cur)), anc};
}
/// Cast obj to a Triangulation handle, or nullptr.
inline std::shared_ptr<PyTriangulation>
asTriangulation(const py::object& obj) {
    try {
        return obj.cast<std::shared_ptr<PyTriangulation>>();
    } catch (const py::cast_error&) {
        return nullptr;
    }
}
struct PySubplotSpec;
/// mpl GridSpec handle — owns or aliases a native plot::GridSpec.
struct PyGridSpec {
    std::shared_ptr<PyFigure> owner;          // owning figure (may be null)
    std::shared_ptr<plot::GridSpec> g;        // keeps the grid alive
    /// For nested grids: the parent handle — keeps the parent grid
    /// (and transitively its own parent chain) alive, since the
    /// native parent chain holds raw pointers back to it.
    std::shared_ptr<PyGridSpec> parent;
};
/// mpl SubplotSpec handle — a cell range inside a GridSpec.
struct PySubplotSpec {
    std::shared_ptr<PyFigure> owner;
    plot::SubplotSpec spec;
    /// Keeps spec.grid (and its parent chain) alive.
    std::shared_ptr<PyGridSpec> gs;
};
/// Aliasing shared_ptr to a GridSpec owned by a figure (the figure
/// keeps it alive; the handle shares the figure's ownership).
inline std::shared_ptr<plot::GridSpec> gridRef(
    const std::shared_ptr<PyFigure>& owner, const plot::GridSpec* g) {
    return std::shared_ptr<plot::GridSpec>(
        std::static_pointer_cast<void>(owner),
        const_cast<plot::GridSpec*>(g));
}
/// mpl SubplotParams — fig.subplotpars (left/bottom/right/top/
/// wspace/hspace live on the figure's top-level GridSpec).
struct PySubplotParams {
    std::shared_ptr<PyFigure> owner;
};
/// mpl ax.table artist handle (TablePlot is an IPlot child).
struct PyTable {
    std::shared_ptr<PyFigure> owner;
    plot::Axes* ax = nullptr;
    plot::IPlot* plot = nullptr;
    std::shared_ptr<plot::IPlot> owned;  ///< after remove()
    /// mpl free-form Artist properties (gid, url, picker,
    /// sketch params, …) with no dedicated C++ field.
    py::dict props_;

};
/// mpl matplotlib.table.Cell — a (row, col) cell handle into a
/// TablePlot. mpl indexing: (row, -1) is a row-label cell,
/// (-1, col) a column-label cell, (-1, -1) the corner.
struct PyCell {
    std::shared_ptr<PyFigure> owner;
    plot::Axes* ax = nullptr;
    plot::TablePlot* table = nullptr;
    int row = 0, col = 0;
    /// Detached cell spec for cells built via vp.table.Cell(...).
    std::string text;
    py::dict props_;

    void touch() {
        if (table) table->touch();
        else if (ax) ax->touch();
    }

    /// The cell's text in the table's storage ("" when out of range).
    [[nodiscard]] std::string cellText() const {
        if (!table) return text;
        if (row == -1 && col == -1) return "";
        if (row == -1)
            return col < (int)table->colLabels.size()
                       ? table->colLabels[size_t(col)]
                       : "";
        if (col == -1)
            return row < (int)table->rowLabels.size()
                       ? table->rowLabels[size_t(row)]
                       : "";
        if (row < (int)table->cellText.size() &&
            col < (int)table->cellText[size_t(row)].size())
            return table->cellText[size_t(row)][size_t(col)];
        return "";
    }
    void setCellText(const std::string& s) {
        if (!table) { text = s; return; }
        if (row == -1 && col == -1) return;
        if (row == -1) {
            if (col >= (int)table->colLabels.size())
                table->colLabels.resize(size_t(col) + 1);
            table->colLabels[size_t(col)] = s;
        } else if (col == -1) {
            if (row >= (int)table->rowLabels.size())
                table->rowLabels.resize(size_t(row) + 1);
            table->rowLabels[size_t(row)] = s;
        } else {
            if (row >= (int)table->cellText.size())
                table->cellText.resize(size_t(row) + 1);
            auto& r = table->cellText[size_t(row)];
            if (col >= (int)r.size()) r.resize(size_t(col) + 1);
            r[size_t(col)] = s;
        }
        table->touch();
    }
};
/// mpl matplotlib.table.CustomCell — Cell with configurable edges.
struct PyCustomCell : PyCell {};
/// mpl matplotlib.table.Cell._text — the cell's Text artist proxy.
struct PyCellText {
    PyCell cell;
    /// mpl free-form Text props (fontsize, family, …).
    py::dict props_;
};
/// Run figure layout so axes->rect is valid (mpl resolves positions
/// lazily at draw; introspection APIs force it).
inline void ensureLayout(PyFigure& f) {
    auto e = f.backend()->extent();
    f.fig().layout({e.width, e.height});
    // mpl axes_locator callables — locator(axes, renderer) returns a
    // figure-fraction Bbox the axes is moved into (Axes.apply_aspect).
    for (auto& [axc, ent] : f.axesLocators_) {
        auto owner = ent.owner.lock();
        if (!owner || ent.locator.is_none()) continue;
        auto* ax = const_cast<plot::Axes*>(axc);
        py::object out =
            ent.locator(py::cast(PyAxes{owner, ax}), py::none());
        double l = 0, b = 0, w = 0, h = 0;
        bool ok = false;
        if (py::isinstance<PyBbox>(out)) {
            auto bb = out.cast<PyBbox>();
            l = bb.xMin(); b = bb.yMin();
            w = bb.xMax() - bb.xMin(); h = bb.yMax() - bb.yMin();
            ok = true;
        } else {
            try {
                auto v = out.cast<std::vector<double>>();
                if (v.size() == 4) {
                    l = v[0]; b = v[1];
                    w = v[2] - v[0]; h = v[3] - v[1];
                    ok = true;
                }
            } catch (...) {
            }
        }
        if (ok && w > 0 && h > 0) {
            ax->rect.x = float(l * e.width);
            ax->rect.width = float(w * e.width);
            ax->rect.y = float(b * e.height);
            ax->rect.height = float(h * e.height);
        }
    }
}
inline const plot::Colormap& cmapArg(const py::object& o) {
    if (o.is_none()) return plot::colormaps::viridis();
    if (py::isinstance<PyColormap>(o)) return *o.cast<PyColormap>().cm;
    if (py::isinstance<py::str>(o))
        return plot::Colormap::byName(o.cast<std::string>());
    throw std::invalid_argument("cmap must be a name or a Colormap");
}
/// Extract the IPlot* behind any artist handle (for colorbar mappable).
inline plot::IPlot* mappableFrom(const py::object& o) {
    if (o.is_none()) return nullptr;
    if (py::isinstance<PyLine2D>(o)) return o.cast<PyLine2D>().line;
    if (py::isinstance<PyCollection>(o)) return o.cast<PyCollection>().scatter;
    if (py::isinstance<PyQuiver>(o)) return o.cast<PyQuiver>().quiver;
    if (py::isinstance<PyImage>(o)) return o.cast<PyImage>().img;
    if (py::isinstance<PyArtist>(o)) return o.cast<PyArtist>().artist;
    if (py::isinstance<PyColl>(o)) {
        auto& c = o.cast<PyColl&>();
        return c.live ? c.live : c.owned.get();
    }
    if (py::isinstance<PyPatch>(o)) return o.cast<PyPatch>().coll;
    return nullptr;
}
/// mpl `Artist.remove()`: detach `p` from whichever axes owns it and
/// return ownership so the Python handle keeps it alive and usable.
/// Returns nullptr when the artist isn't currently on any axes.
inline std::shared_ptr<plot::IPlot> detachArtist(PyFigure& f,
                                                 plot::IPlot* p) {
    if (!p) return nullptr;
    for (auto* ax : f.fig().allAxes())
        if (auto owned = ax->removePlot(p)) return owned;
    return nullptr;
}
} // namespace vpbind
