// Helper module: 21_patches_plot
#pragma once
#include "20_legend_savefig.hpp"
namespace vpbind {
/// The camera for a new 3D plot on `a`: reuses the existing Axes3DPlot
/// box camera (expanding its data range to cover `v`), else creates the
/// mplot3d box + a fresh camera from pending/mpl-default view angles.
inline plot::Camera3D cameraFor3D(PyAxes& a, const plot::Viewport& v) {
    for (auto& p : a.ax->plots()) {
        auto* box = dynamic_cast<plot::Axes3DPlot*>(p.get());
        if (!box) continue;
        // Union the new data range into the box (mpl 3D autoscaled box).
        // Manually limited axes keep their limits (mpl set_*lim3d turns
        // autoscale off for that axis); displayRange() applies the mpl
        // margins + 1/48 view margin on top.
        auto vr = box->range();
        auto uni = [](plot::Range& r, const plot::Range& o) {
            r.min = std::min(r.min, o.min); r.max = std::max(r.max, o.max);
        };
        if (!box->manualX()) uni(vr.x, v.x);
        if (!box->manualY()) uni(vr.y, v.y);
        if (!box->manualZ()) uni(vr.z, v.z);
        box->setRange(vr, box->manualX(), box->manualY(), box->manualZ());
        const auto& dr = box->displayRange();
        for (auto& q : a.ax->plots())
            if (auto* cam = q->camera3D()) {
                cam->dataMin = {dr.x.min, dr.y.min, dr.z.min};
                cam->dataMax = {dr.x.max, dr.y.max, dr.z.max};
            }
        return *box->camera3D();
    }
    // mpl view_init defaults: elev=30, azim=-60, roll=0.
    float elev = 30.0f, azim = -60.0f, roll = 0.0f;
    if (auto it = gView3d.find(a.ax); it != gView3d.end()) {
        elev = it->second[0]; azim = it->second[1]; roll = it->second[2];
    }
    auto cam = plot::Camera3D::viewInit(elev, azim, roll);
    auto ext = a.owner->backend()->extent();
    if (ext.height > 0)
        cam.aspect = float(ext.width) / float(ext.height);
    cam.dataMin = {v.x.min, v.y.min, v.z.min};
    cam.dataMax = {v.x.max, v.y.max, v.z.max};
    a.ax->addPlot(std::make_unique<plot::Axes3DPlot>(cam, v));
    return cam;
}
/// mpl Axes3D.view_init: rotate every 3D camera on the axes, keeping
/// each camera's target distance/aspect/data box.
inline void viewInit3D(PyAxes& a, float elev, float azim, float roll) {
    gView3d[a.ax] = {elev, azim, roll};
    for (auto& p : a.ax->plots()) {
        auto* cam = p->camera3D();
        if (!cam) continue;
        auto keep = *cam;
        float dx = keep.eye.x - keep.target.x,
              dy = keep.eye.y - keep.target.y,
              dz = keep.eye.z - keep.target.z;
        float dist = std::sqrt(dx * dx + dy * dy + dz * dz);
        *cam = plot::Camera3D::viewInit(elev, azim, roll, keep.target,
                                        dist > 0.0f ? dist : 10.0f);
        cam->aspect = keep.aspect;
        cam->dataMin = keep.dataMin;
        cam->dataMax = keep.dataMax;
        // Axes3DPlot geometry depends on eye direction — force rebuild.
        if (auto* box = dynamic_cast<plot::Axes3DPlot*>(p.get()))
            box->setRange(box->range());
    }
    a.ax->touch();
}
/// mpl Axes3D.errorbar(x, y, z, xerr=, yerr=, zerr=, ...).
inline void axesErrorbar3D(PyAxes& a, const py::object& x, const py::object& y,
                    const py::object& z, const py::object& xerr,
                    const py::object& yerr, const py::object& zerr,
                    const py::object& color, float markersize,
                    const std::string& label) {
    auto xv = toFloats(x), yv = toFloats(y), zv = toFloats(z);
    auto v = range3(xv, yv, zv);
    plot::Errorbar3DConfig cfg;
    cfg.label = label;
    if (auto c = parseColor(color); c.a > 0)
        cfg.markerColor = cfg.errorbarColor = c;
    if (markersize > 0) cfg.markerSize = markersize * pt2px(*a.ax);
    // mpl err semantics: scalar broadcasts; (N,) symmetric;
    // (2,N) → [lower, upper] asymmetric.
    auto applyErr = [&](const py::object& e, std::vector<float>& sym,
                        std::vector<float>& lo, std::vector<float>& hi,
                        size_t n) {
        if (e.is_none()) return;
        if (py::isinstance<py::float_>(e) || py::isinstance<py::int_>(e)) {
            sym.assign(n, e.cast<float>());
            return;
        }
        auto seq = py::cast<py::sequence>(e);
        if (seq.size() == 2 && py::isinstance<py::sequence>(seq[0])) {
            lo = toFloats(seq[0].cast<py::object>());
            hi = toFloats(seq[1].cast<py::object>());
            return;
        }
        sym = toFloats(e);
    };
    size_t n = xv.size();
    applyErr(xerr, cfg.xerr, cfg.xerrLower, cfg.xerrUpper, n);
    applyErr(yerr, cfg.yerr, cfg.yerrLower, cfg.yerrUpper, n);
    applyErr(zerr, cfg.zerr, cfg.zerrLower, cfg.zerrUpper, n);
    auto cam = cameraFor3D(a, v);
    auto p = std::make_unique<plot::Errorbar3D>(
        std::move(xv), std::move(yv), std::move(zv), cfg);
    p->setCamera(cam);
    a.ax->addPlot(std::move(p));
    a.ax->touch();
}
/// mpl Axes3D.text(x, y, z, s, ...).
inline void axesText3D(PyAxes& a, float x, float y, float z,
                const std::string& s, const py::object& color,
                float fontsize) {
    plot::Text3DItem it;
    it.x = x; it.y = y; it.z = z; it.text = s;
    if (auto c = parseColor(color); c.a > 0) it.color = c;
    if (fontsize > 0) it.fontSize = fontsize;
    plot::Viewport v;
    v.x = {x, x}; v.y = {y, y}; v.z = {z, z};
    // Pad zero-span ranges so the box is non-degenerate.
    if (v.x.span() == 0) { v.x.min -= 1; v.x.max += 1; }
    if (v.y.span() == 0) { v.y.min -= 1; v.y.max += 1; }
    if (v.z.span() == 0) { v.z.min -= 1; v.z.max += 1; }
    auto cam = cameraFor3D(a, v);
    auto p = std::make_unique<plot::Text3D>(
        std::vector<plot::Text3DItem>{it});
    p->setCamera(cam);
    a.ax->addPlot(std::move(p));
    a.ax->touch();
}
// --- pyplot-style module state (figure registry / current figure) ---
// mpl keeps a global figure registry (_pylab_helpers.Gcf): every
// pyplot-created figure gets an integer `number` (auto-incremented)
// and an optional string label; figure(num) activates an existing
// figure when the number/label matches. `gCurrentFig` is the active
// figure (mpl: the most recently created/activated managed figure);
// `gFigReg` holds all managed figures in creation order.
struct FigRegEntry {
    int num;
    std::string label;
    std::shared_ptr<PyFigure> fig;
};
inline std::vector<FigRegEntry> gFigReg;
inline int gNextFigNum = 1;
inline std::shared_ptr<PyFigure> gCurrentFig;
inline bool gInteractive = false;
inline std::string gBackend = "headless";   // the only real backend so far
/// mpl mpl_connect/mpl_disconnect: registered callback ids. The
/// headless backend never fires events, but the connect/disconnect
/// bookkeeping (cid numbering, removal, KeyError on unknown cid)
/// matches matplotlib.
struct EventCallback {
    std::string event;
    py::object func;
};
inline std::unordered_map<int, EventCallback> gEventCallbacks;
inline int gNextCid = 0;
inline void registerFigure(const std::shared_ptr<PyFigure>& f, int num,
                    const std::string& label) {
    f->num_ = num;
    f->label_ = label;
    gFigReg.push_back({num, label, f});
    gCurrentFig = f;
}
/// Next unused figure number (mpl: max managed number + 1 after close).
inline int allocFigNum() {
    const int n = gNextFigNum;
    gNextFigNum = gFigReg.empty()
        ? 1
        : std::ranges::max(
              gFigReg | std::views::transform(&FigRegEntry::num)) + 1;
    return n;
}
inline std::shared_ptr<PyFigure> gcf() {
    if (!gCurrentFig) {
        auto f = std::make_shared<PyFigure>(800, 600, 100.0f);
        registerFigure(f, allocFigNum(), "");
    }
    return gCurrentFig;
}
inline PyAxes gca() {
    auto f = gcf();
    auto all = f->fig().allAxes();
    if (!f->currentAx_ ||
        std::ranges::find(all, f->currentAx_) == all.end())
        // mpl Figure.gca: current axes if any, else the most recently
        // added, else a new default axes.
        f->currentAx_ = all.empty() ? f->addAxes() : all.back();
    return {f, f->currentAx_};
}
/// mpl `plot(y)` → implicit x = 0..n-1.
inline py::object implicitX(const py::object& y) {
    auto n = toFloats(y).size();
    std::vector<float> xv(n);
    for (size_t i = 0; i < n; ++i) xv[i] = float(i);
    return py::cast(xv);
}
/// Python value → rcParam value string (booleans lowercased for the
/// .mplstyle parser, sequences comma-joined).
inline std::string rcValueStr(const py::object& v) {
    if (py::isinstance<py::bool_>(v))
        return v.cast<bool>() ? "true" : "false";
    if (py::isinstance<py::str>(v)) return v.cast<std::string>();
    if (py::isinstance<py::sequence>(v)) {
        std::string s;
        for (auto e : v) {
            if (!s.empty()) s += ",";
            s += py::str(e).cast<std::string>();
        }
        return s;
    }
    return py::str(v).cast<std::string>();
}
/// mpl rcParams — dict-like proxy over rc::set. The C++ side has no
/// key→value reverse map, so reads return values written through this
/// proxy (or raise KeyError), matching mpl's write-mostly usage.
class PyRcParams {
public:
    void set(const std::string& k, const py::object& v) {
        if (!plot::rc::set(k, rcValueStr(v)))
            throw py::key_error("unknown rcParam '" + k + "'");
        shadow_[k] = v;
    }
    py::object get(const std::string& k) const {
        auto it = shadow_.find(k);
        if (it == shadow_.end())
            throw py::key_error("rcParam '" + k + "' not set via rcParams");
        return it->second;
    }
    bool contains(const std::string& k) const {
        return shadow_.contains(k);
    }
    std::vector<std::string> keys() const {
        std::vector<std::string> ks;
        ks.reserve(shadow_.size());
        for (const auto& [k, _] : shadow_) ks.push_back(k);
        return ks;
    }
    void clear() { shadow_.clear(); }

private:
    std::unordered_map<std::string, py::object> shadow_;
};
/// plt.style.context — RAII guard for `with` blocks.
struct PyStyleContext {
    explicit PyStyleContext(plot::rc::Context c) : ctx(std::move(c)) {}
    PyStyleContext& enter() { return *this; }
    void exit(const py::object&, const py::object&, const py::object&) {
        ctx.reset();
    }
    std::optional<plot::rc::Context> ctx;
};
/// The module-level `rcParams` object — `rc()`/`rcdefaults()` share its
/// shadow map so writes are visible via either path.
inline std::shared_ptr<PyRcParams> gRcParams = std::make_shared<PyRcParams>();
/// ── Generic mpl Artist surface ─────────────────────────────────────
/// Every artist handle gets a `props_` dict holding the free-form mpl
/// artist state that has no dedicated C++ field (gid, url, picker,
/// sketch params, clip box/path, path effects, …). `defArtistAPI` fills
/// in the shared `Artist` methods — it only registers names the class
/// doesn't already provide, so native implementations always win.
template<typename T> std::shared_ptr<PyFigure> artistOwner(T& t) {
    if constexpr (requires { t.owner; }) return t.owner;
    else return {};
}
template<typename T> plot::Axes* artistAxes(T& t) {
    if constexpr (requires { t.ax; }) return t.ax;
    else return nullptr;
}
template<typename T> void artistTouch(T& t) {
    if constexpr (requires { t.touch(); }) t.touch();
    else if (auto* ax = artistAxes(t)) ax->touch();
    else if (auto o = artistOwner(t)) o->fig().markStale();
}
/// mpl per-class zorder defaults (lines.py, collections.py, text.py,
/// legend.py …). Handles with native zorder keep theirs; these feed the
/// props_-backed fallback getter.
inline float artistZorderDefault(const PyLine2D&) { return 2.f; }
inline float artistZorderDefault(const PyCollection&) { return 1.f; }
inline float artistZorderDefault(const PyColl&) { return 1.f; }
inline float artistZorderDefault(const PyImage&) { return 0.f; }
inline float artistZorderDefault(const PyText&) { return 3.f; }
inline float artistZorderDefault(const PyAnnotation&) { return 3.f; }
inline float artistZorderDefault(const PyTitle&) { return 3.f; }
inline float artistZorderDefault(const PyLegend&) { return 5.f; }
inline float artistZorderDefault(const PyAxes&) { return 0.f; }
inline float artistZorderDefault(const PyFigure&) { return 0.f; }
template<typename T> float artistZorderDefault(const T&) { return 1.f; }
inline py::object aProp(const py::dict& p, const char* k,
                        const py::object& def) {
    py::str key(k);
    return p.contains(key) ? p[key] : def;
}
/// The backing IPlot for hit-testing (`contains`) where the handle has
/// one (LinePlot/ScatterPlot/QuiverPlot/…).
template<typename T> plot::IPlot* artistPlot(T& t) {
    if constexpr (requires { t.plot; }) return t.plot;
    else if constexpr (requires { t.line; }) return t.line;
    else if constexpr (requires { t.axl; }) return t.axl;
    else if constexpr (requires { t.scatter; }) return t.scatter;
    else if constexpr (requires { t.quiver; }) return t.quiver;
    else if constexpr (requires { t.barbs; }) return t.barbs;
    else if constexpr (requires { t.key; }) return t.key;
    else if constexpr (requires { t.sp; }) return t.sp;
    else if constexpr (requires { t.img; }) return t.img;
    else if constexpr (requires { t.artist; }) return t.artist;
    else if constexpr (requires { t.cs; }) return t.cs;
    else return nullptr;
}
/// The first Axes3DPlot box on `a` (nullptr on 2D axes).
inline plot::Axes3DPlot* firstAxes3D(plot::Axes& ax) {
    for (auto& p : ax.plots())
        if (auto* b = dynamic_cast<plot::Axes3DPlot*>(p.get()))
            return b;
    return nullptr;
}
/// mpl set_xlim3d/set_ylim3d/set_zlim3d: replace one axis of the 3D box
/// range, mark it manual, and mirror into every camera's data box.
inline void setLim3D(PyAxes& a, int axis, float lo, float hi) {
    auto* box = firstAxes3D(*a.ax);
    if (!box) return;
    auto v = box->range();
    plot::Range r{lo, hi};
    switch (axis) {
    case 0: v.x = r; break;
    case 1: v.y = r; break;
    default: v.z = r; break;
    }
    box->setRange(v, axis == 0 || box->manualX(),
                  axis == 1 || box->manualY(),
                  axis == 2 || box->manualZ());
    // prepare() re-syncs every 3D camera's data box from displayRange().
    a.ax->touch();
}
/// mpl get_xlim3d/get_ylim3d/get_zlim3d → (lo, hi) of the displayed
/// 3D box (autoscale margins included, like mpl viewLim).
inline py::tuple getLim3D(const PyAxes& a, int axis) {
    if (auto* box = firstAxes3D(const_cast<plot::Axes&>(*a.ax))) {
        const auto& dr = box->displayRange();
        const auto& r = axis == 0 ? dr.x : axis == 1 ? dr.y : dr.z;
        return py::make_tuple(r.min, r.max);
    }
    const auto& v = a.ax->viewport();
    const auto& r = axis == 0 ? v.x : axis == 1 ? v.y : v.z;
    return py::make_tuple(r.min, r.max);
}
} // namespace vpbind
