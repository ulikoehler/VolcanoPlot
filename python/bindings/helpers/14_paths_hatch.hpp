// Helper module: 14_paths_hatch
#pragma once
#include "13_offsetbox_tri_markers.hpp"
namespace vpbind {
/// Fill `verts`/`codes` for one pattern (mpl set_vertices_and_codes).
inline void hatchFill(const HatchSpec& s, plot::Point2D* verts,
                      uint8_t* codes) {
    using C = plot::Path::Code;
    auto line = [&](float x0, float y0, float x1, float y1, int i) {
        verts[2 * i]     = {x0, y0}; codes[2 * i]     = C::MoveTo;
        verts[2 * i + 1] = {x1, y1}; codes[2 * i + 1] = C::LineTo;
    };
    switch (s.kind) {
    case HatchKind::Horizontal:
        for (int i = 0; i < s.numLines; ++i) {
            float st = (float(i) + 0.5f) / s.numLines;
            line(0.0f, st, 1.0f, st, i);
        }
        break;
    case HatchKind::Vertical:
        for (int i = 0; i < s.numLines; ++i) {
            float st = (float(i) + 0.5f) / s.numLines;
            line(st, 0.0f, st, 1.0f, i);
        }
        break;
    case HatchKind::NorthEast:
        for (int i = 0; i <= s.numLines; ++i) {
            float st = -0.5f + float(i) / s.numLines;
            line(st, -st, 1.0f + st, 1.0f - st, i);
        }
        break;
    case HatchKind::SouthEast:
        for (int i = 0; i <= s.numLines; ++i) {
            float st = -0.5f + float(i) / s.numLines;
            line(st, 1.0f + st, 1.0f + st, st, i);
        }
        break;
    case HatchKind::SmallCircles: case HatchKind::LargeCircles:
    case HatchKind::SmallFilledCircles: case HatchKind::Stars: {
        if (s.numRows <= 0) break;
        float offset = 1.0f / s.numRows;
        std::vector<plot::Point2D> sv;
        std::vector<uint8_t> sc;
        for (size_t i = 0; i < s.shape.vertices.size(); ++i) {
            sv.push_back({s.shape.vertices[i].x * offset * s.size,
                          s.shape.vertices[i].y * offset * s.size});
            sc.push_back(uint8_t(s.shape.codes[i]));
        }
        if (!s.filled) {  // forward then 0.9-reversed
            size_t n = sv.size();
            for (size_t i = 0; i < n; ++i) {
                sv.push_back({sv[n - 1 - i].x * 0.9f,
                              sv[n - 1 - i].y * 0.9f});
                sc.push_back(sc[i]);
            }
        }
        size_t per = sv.size(), cur = 0;
        for (int row = 0; row <= s.numRows; ++row) {
            int ncols = (row % 2 == 0) ? s.numRows + 1 : s.numRows;
            float rowPos = row * offset;
            for (int col = 0; col < ncols; ++col) {
                // Even rows span [0, 1] with numRows+1 cols; odd rows
                // span [offset/2, 1-offset/2] with numRows cols (mpl).
                float colPos = (row % 2 == 0)
                    ? float(col) / s.numRows
                    : offset * 0.5f +
                      (ncols > 1 ? float(col) * (1.0f - offset) /
                                       float(ncols - 1)
                                 : 0.0f);
                for (size_t k = 0; k < per; ++k) {
                    verts[cur + k] = {sv[k].x + colPos,
                                      sv[k].y + rowPos};
                    codes[cur + k] = sc[k];
                }
                cur += per;
            }
        }
        break;
    }
    default: break;
    }
}
/// mpl hatch.get_path — combined hatch path over all 8 mpl pattern
/// types, in _hatch_types order.
inline plot::Path hatchPathFor(const std::string& hatch,
                               int density) {
    static constexpr HatchKind kinds[] = {
        HatchKind::Horizontal, HatchKind::Vertical,
        HatchKind::NorthEast, HatchKind::SouthEast,
        HatchKind::SmallCircles, HatchKind::LargeCircles,
        HatchKind::SmallFilledCircles, HatchKind::Stars};
    std::vector<HatchSpec> specs;
    int total = 0;
    for (auto k : kinds) {
        specs.push_back(hatchSpecFor(k, hatch, density));
        total += specs.back().numVertices;
    }
    plot::Path out;
    out.vertices.resize(total);
    out.codes.resize(total);
    size_t cur = 0;
    for (auto& s : specs) {
        if (s.numVertices > 0) {
            hatchFill(s, out.vertices.data() + cur,
                      reinterpret_cast<uint8_t*>(out.codes.data()) + cur);
            cur += s.numVertices;
        }
    }
    return out;
}
// ── mpl hatch pattern classes (vp.hatch) ─────────────────────────
struct PyHatchPattern {
    std::string hatch;
    int density = 6;
    int numVertices = 0;
    virtual ~PyHatchPattern() = default;
    virtual HatchSpec spec() const {
        return hatchSpecFor(HatchKind::Base, hatch, density);
    }
    /// mpl set_vertices_and_codes — fills numpy arrays in place.
    void setVerticesAndCodes(py::array_t<double> verts,
                             py::array_t<uint8_t> codes) {
        auto s = spec();
        if (s.numVertices == 0) return;
        auto v = verts.mutable_unchecked<2>();
        auto c = codes.mutable_unchecked<1>();
        std::vector<plot::Point2D> tv(s.numVertices);
        std::vector<uint8_t> tc(s.numVertices);
        hatchFill(s, tv.data(), tc.data());
        for (int i = 0; i < s.numVertices && i < int(tv.size()); ++i) {
            if (i < v.shape(0)) { v(i, 0) = tv[i].x; v(i, 1) = tv[i].y; }
            if (i < c.shape(0)) c(i) = tc[i];
        }
    }
};
struct PyHatchHorizontal : PyHatchPattern {
    int numLines = 0;
    PyHatchHorizontal(const std::string& h, int d) {
        hatch = h; density = d;
        auto s = spec(); numLines = s.numLines;
        numVertices = s.numVertices;
    }
    HatchSpec spec() const override {
        return hatchSpecFor(HatchKind::Horizontal, hatch, density);
    }
};
struct PyHatchVertical : PyHatchPattern {
    int numLines = 0;
    PyHatchVertical(const std::string& h, int d) {
        hatch = h; density = d;
        auto s = spec(); numLines = s.numLines;
        numVertices = s.numVertices;
    }
    HatchSpec spec() const override {
        return hatchSpecFor(HatchKind::Vertical, hatch, density);
    }
};
struct PyHatchNorthEast : PyHatchPattern {
    int numLines = 0;
    PyHatchNorthEast(const std::string& h, int d) {
        hatch = h; density = d;
        auto s = spec(); numLines = s.numLines;
        numVertices = s.numVertices;
    }
    HatchSpec spec() const override {
        return hatchSpecFor(HatchKind::NorthEast, hatch, density);
    }
};
struct PyHatchSouthEast : PyHatchPattern {
    int numLines = 0;
    PyHatchSouthEast(const std::string& h, int d) {
        hatch = h; density = d;
        auto s = spec(); numLines = s.numLines;
        numVertices = s.numVertices;
    }
    HatchSpec spec() const override {
        return hatchSpecFor(HatchKind::SouthEast, hatch, density);
    }
};
struct PyHatchShapes : PyHatchPattern {
    int numRows = 0, numShapes = 0;
    float size = 0.0f;
    bool filled = false;
    PyHatchShapes() = default;
    PyHatchShapes(const std::string& h, int d) { hatch = h; density = d; }
    void finish(HatchKind k) {
        auto s = hatchSpecFor(k, hatch, density);
        numRows = s.numRows; numShapes = s.numShapes;
        numVertices = s.numVertices;
    }
};
struct PyHatchCircles : PyHatchShapes {
    PyHatchCircles(const std::string& h, int d) : PyHatchShapes(h, d) {
        finish(HatchKind::Circles); size = 0.2f;
    }
    HatchSpec spec() const override {
        return hatchSpecFor(HatchKind::Circles, hatch, density);
    }
};
struct PyHatchSmallCircles : PyHatchCircles {
    PyHatchSmallCircles(const std::string& h, int d) : PyHatchCircles(h, d) {
        finish(HatchKind::SmallCircles); size = 0.2f;
    }
    HatchSpec spec() const override {
        return hatchSpecFor(HatchKind::SmallCircles, hatch, density);
    }
};
struct PyHatchLargeCircles : PyHatchCircles {
    PyHatchLargeCircles(const std::string& h, int d) : PyHatchCircles(h, d) {
        finish(HatchKind::LargeCircles); size = 0.35f;
    }
    HatchSpec spec() const override {
        return hatchSpecFor(HatchKind::LargeCircles, hatch, density);
    }
};
struct PyHatchSmallFilledCircles : PyHatchCircles {
    PyHatchSmallFilledCircles(const std::string& h, int d)
        : PyHatchCircles(h, d) {
        finish(HatchKind::SmallFilledCircles);
        size = 0.1f; filled = true;
    }
    HatchSpec spec() const override {
        return hatchSpecFor(HatchKind::SmallFilledCircles, hatch, density);
    }
};
struct PyHatchStars : PyHatchShapes {
    PyHatchStars(const std::string& h, int d) : PyHatchShapes(h, d) {
        finish(HatchKind::Stars);
        size = 1.0f / 3.0f; filled = true;
    }
    HatchSpec spec() const override {
        return hatchSpecFor(HatchKind::Stars, hatch, density);
    }
};
// ── mpl matplotlib.layout_engine ─────────────────────────────────
struct PyLayoutEngine {
    py::dict params;
    bool adjustCompatible = true;    // mpl _adjust_compatible
    bool colorbarGridspec = true;    // mpl _colorbar_gridspec
    virtual ~PyLayoutEngine() = default;
    virtual std::string engineName() const { return ""; }
    /// Apply the engine's params to the figure's native layout knobs.
    virtual void applyTo(plot::Figure&) const {}
};
struct PyLayoutTight : PyLayoutEngine {
    PyLayoutTight() {
        params["pad"] = 1.08;
        params["h_pad"] = py::none();
        params["w_pad"] = py::none();
        params["rect"] = py::make_tuple(0, 0, 1, 1);
    }
    std::string engineName() const override { return "tight"; }
    void applyTo(plot::Figure& f) const override {
        if (params.contains("pad") && !params["pad"].is_none())
            f.tightPadScale =
                params["pad"].cast<float>() / 1.08f;
        if (params.contains("rect") && !params["rect"].is_none()) {
            auto r = params["rect"].cast<std::vector<float>>();
            if (r.size() == 4)
                f.tightRect = std::array{r[0], r[1], r[2], r[3]};
        }
    }
};
struct PyLayoutConstrained : PyLayoutEngine {
    PyLayoutConstrained() {
        params["h_pad"] = 0.04167;
        params["w_pad"] = 0.04167;
        params["hspace"] = 0.02;
        params["wspace"] = 0.02;
        params["rect"] = py::make_tuple(0, 0, 1, 1);
        params["compress"] = false;
    }
    std::string engineName() const override { return "constrained"; }
    void applyTo(plot::Figure& f) const override {
        if (params.contains("wspace") && !params["wspace"].is_none())
            f.constrainedWSpace = params["wspace"].cast<float>();
        if (params.contains("hspace") && !params["hspace"].is_none())
            f.constrainedHSpace = params["hspace"].cast<float>();
    }
};
struct PyLayoutPlaceHolder : PyLayoutEngine {};
/// mpl Figure.set_layout_engine: accepts None, a name
/// ('tight'/'constrained'/'compressed'/'none'), or a LayoutEngine
/// instance; stores the object and applies its params natively.
inline void installLayoutEngine(PyFigure& f, const py::object& engine,
                                const py::kwargs& kw) {
    if (engine.is_none() ||
        (py::isinstance<py::str>(engine) &&
         engine.cast<std::string>() == "none")) {
        f.fig().setTightLayout(false);
        f.fig().setConstrainedLayout(false);
        f.fig().tightRect.reset();
        f.fig().tightPadScale = 1.0f;
        f.layoutEngine_ = py::none();
        return;
    }
    py::object engObj;
    if (py::isinstance<py::str>(engine)) {
        std::string e = engine.cast<std::string>();
        if (e == "tight")
            engObj = py::cast(PyLayoutTight{});
        else if (e == "compressed") {
            // mpl 'compressed' = ConstrainedLayoutEngine(compress=True)
            auto c = PyLayoutConstrained{};
            c.params["compress"] = true;
            engObj = py::cast(c);
        } else if (e == "constrained")
            engObj = py::cast(PyLayoutConstrained{});
        else
            throw py::value_error("unknown layout engine: " + e);
    } else {
        engObj = engine;
    }
    auto* eng = engObj.cast<PyLayoutEngine*>();
    if (!eng)
        throw py::type_error(
            "layout must be None, a string, or a LayoutEngine");
    if (kw) {
        for (auto kv : kw) {
            std::string k = py::str(kv.first).cast<std::string>();
            if (!eng->params.contains(k.c_str()))
                throw py::type_error(
                    "unexpected keyword argument: " + k);
            eng->params[k.c_str()] = kv.second;
        }
    }
    std::string name = eng->engineName();
    f.fig().setTightLayout(name == "tight");
    f.fig().setConstrainedLayout(name == "constrained");
    eng->applyTo(f.fig());
    f.layoutEngine_ = engObj;
}
/// mpl MarkerStyle._half_fill.
inline bool markerHalfFill(const PyMarkerStyle& ms) {
    return ms.fill == plot::MarkerFill::Left ||
           ms.fill == plot::MarkerFill::Right ||
           ms.fill == plot::MarkerFill::Top ||
           ms.fill == plot::MarkerFill::Bottom;
}
/// The mpl geometry/transform spec for a marker — mirrors
/// markers.MarkerStyle._set_* for every standard marker.
struct MplMarkerSpec {
    plot::Path path;
    std::optional<plot::Path> altPath;
    plot::Affine2D transform;
    std::optional<plot::Affine2D> altTransform;
    double snap = std::numeric_limits<double>::quiet_NaN();  // NaN → None
    const char* join = "round";  // mpl default joinstyle
    bool filled = true;
};
} // namespace vpbind
