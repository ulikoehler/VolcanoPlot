// pyplot bindings — generated part 03
#pragma once
#include "../common.hpp"
namespace vpbind {
inline void pyplot_003(py::module_& m) {
    m.def("fignum_exists",
             [](int num) {
                 for (auto& e : gFigReg)
                     if (e.num == num) return true;
                 return false;
             },
             py::arg("num"));
    m.def("get_fignums",
             [] {
                 // mpl returns the numbers sorted ascending.
                 std::vector<int> nums;
                 nums.reserve(gFigReg.size());
                 for (auto& e : gFigReg) nums.push_back(e.num);
                 std::ranges::sort(nums);
                 return py::cast(nums);
             });
    m.def("get_figlabels",
             [] {
                 // mpl: the *labels* of managed figures (str num only;
                 // int-numbered figures have an empty label).
                 py::list out;
                 for (auto& e : gFigReg) out.append(e.label);
                 return out;
             });
    m.def("axes",
             [](const py::object& rect, const py::object& projection,
                bool polar, py::kwargs kw) {
                 // mpl plt.axes(rect=None|subplot int|SubplotSpec, ...).
                 auto f = gcf();
                 PyAxes out;
                 const PySubplotSpec* ss = nullptr;
                 try { ss = rect.cast<const PySubplotSpec*>(); }
                 catch (const py::cast_error&) {}
                 if (ss) {
                     // mpl plt.axes(gs[i, j]) — a SubplotSpec arg.
                     out = wrapAxes(f, f->fig().addAxes(ss->spec));
                     out.gsKeepAlive = ss->gs;
                 } else if (rect.is_none()) {
                     auto* ax = f->fig().allAxes().empty()
                         ? f->addAxes()
                         : f->fig().allAxes().back();
                     out = wrapAxes(f, ax);
                 } else if (py::isinstance<py::int_>(rect)) {
                     int code = rect.cast<int>();
                     uint32_t nrows = uint32_t(code / 100);
                     uint32_t ncols = uint32_t(code / 10 % 10);
                     uint32_t index = uint32_t(code % 10);
                     out = subplotAt(f, nrows, ncols,
                                     (index - 1) / ncols,
                                     (index - 1) % ncols, "");
                 } else {
                     auto r = rect.cast<std::vector<float>>();
                     if (r.size() != 4)
                         throw std::invalid_argument(
                             "axes() rect must be [left, bottom, w, h]");
                     out = wrapAxes(f, f->addAxesFraction(
                                        r[0], r[1], r[2], r[3]));
                 }
                 if (polar)
                     out.ax->setProjection("polar");
                 if (!projection.is_none())
                     out.ax->setProjection(
                         projNameFrom(projection));
                 return typedAxes(out);
             },
             py::arg("rect") = py::none(), py::arg("projection") = py::none(),
             py::arg("polar") = false,
             "mpl plt.axes() — add/activate an axes on the current figure.");
    m.def("delaxes",
             [](const py::object& axObj) {
                 // mpl plt.delaxes(ax=None): remove from current figure.
                 auto f = gcf();
                 plot::Axes* target = nullptr;
                 if (axObj.is_none())
                     target = f->currentAx_ ? f->currentAx_
                            : (f->fig().allAxes().empty()
                                   ? nullptr : f->fig().allAxes().back());
                 else
                     target = axObj.cast<PyAxes>().ax;
                 if (target) {
                     auto removed = f->fig().removeAxes(target);
                     if (f->currentAx_ == target)
                         f->currentAx_ = nullptr;
                 }
             },
             py::arg("ax") = py::none());
    m.def("sca",
             [](PyAxes& a) {
                 // mpl pyplot.sca — set current figure+axes.
                 gCurrentFig = a.owner;
                 a.owner->currentAx_ = a.ax;
             },
             py::arg("ax"));
    m.def("draw",
             [] {
                 auto f = gcf();
                 f->renderer()->renderFrame(f->fig());
             });
    m.def("findobj",
             [](const py::object& o,
                const py::object& match) -> py::object {
                 py::list out;
                 if (o.is_none()) {
                     if (gCurrentFig)
                         return py::cast(gCurrentFig)
                             .attr("findobj")(match);
                     return out;
                 }
                 return o.attr("findobj")(match);
             },
             py::arg("o") = py::none(), py::arg("match") = py::none());
    m.def("figtext",
             [](float x, float y, const std::string& s,
                const py::kwargs& kw) {
                 return py::cast(gcf()).attr("text")(x, y, s,
                                                     **py::kwargs(kw));
             },
             py::arg("x"), py::arg("y"), py::arg("s"));
    m.def("figimage",
             [](const py::object& X, uint32_t xo, uint32_t yo,
                const std::string& cmap) {
                 return py::cast(gcf()).attr("figimage")(
                     X, py::arg("xo") = xo, py::arg("yo") = yo,
                     py::arg("cmap") = cmap);
             },
             py::arg("X"), py::arg("xo") = 0, py::arg("yo") = 0,
             py::arg("cmap") = "viridis");
    m.def("sci",
             [](const py::object& im) {
                 auto a = gca();
                 a.owner->currentMappable_[a.ax] = im;
             },
             py::arg("im"));
    m.def("gci",
             [] {
                 if (!gCurrentFig) return py::object(py::none());
                 auto a = gca();
                 auto it = a.owner->currentMappable_.find(a.ax);
                 return it == a.owner->currentMappable_.end()
                            ? py::object(py::none()) : it->second;
             });
        // ── Reference lines / layout on the current axes/figure ──
    m.def("axhline",
             [](const py::object& y, const py::object& color, float lw) {
                 auto ax = gca();
                 ax.ax->axhline(
                     scalarUnits(y, ax, false),
                     lineColor(color, plot::Color::black()), lw);
             },
             py::arg("y") = 0.0f, py::arg("color") = py::none(),
             py::arg("linewidth") = 1.5f);
    m.def("axvline",
             [](const py::object& x, const py::object& color, float lw) {
                 auto ax = gca();
                 ax.ax->axvline(
                     scalarUnits(x, ax, true),
                     lineColor(color, plot::Color::black()), lw);
             },
             py::arg("x") = 0.0f, py::arg("color") = py::none(),
             py::arg("linewidth") = 1.5f);
    m.def("axhspan",
             [](const py::object& ymin, const py::object& ymax,
                const py::object& color, const py::kwargs& kw) {
                 auto ax = gca();
                 auto& p = ax.ax->axhspan(
                     scalarUnits(ymin, ax, false),
                     scalarUnits(ymax, ax, false), spanColor(color, kw));
                 if (kw && kw.contains("label") && !kw["label"].is_none())
                     p.setLabel(kw["label"].cast<std::string>());
             },
             py::arg("ymin"), py::arg("ymax"),
             py::arg("color") = py::none());
    m.def("axvspan",
             [](const py::object& xmin, const py::object& xmax,
                const py::object& color, const py::kwargs& kw) {
                 auto ax = gca();
                 auto& p = ax.ax->axvspan(
                     scalarUnits(xmin, ax, true),
                     scalarUnits(xmax, ax, true), spanColor(color, kw));
                 if (kw && kw.contains("label") && !kw["label"].is_none())
                     p.setLabel(kw["label"].cast<std::string>());
             },
             py::arg("xmin"), py::arg("xmax"),
             py::arg("color") = py::none());
    m.def("hlines",
             [](const py::object& y, float xmin, float xmax,
                const py::object& color, float lw) {
                 auto ax = gca();
                 ax.ax->hlines(
                     toFloatList(y), xmin, xmax,
                     lineColor(color, plot::Color::black()), lw);
             },
             py::arg("y"), py::arg("xmin"), py::arg("xmax"),
             py::arg("color") = py::none(), py::arg("linewidth") = 1.5f);
    m.def("vlines",
             [](const py::object& x, float ymin, float ymax,
                const py::object& color, float lw) {
                 auto ax = gca();
                 ax.ax->vlines(
                     toFloatList(x), ymin, ymax,
                     lineColor(color, plot::Color::black()), lw);
             },
             py::arg("x"), py::arg("ymin"), py::arg("ymax"),
             py::arg("color") = py::none(), py::arg("linewidth") = 1.5f);
        // mpl plt.tight_layout(pad, h_pad, w_pad, rect) — installs the
        // tight engine on the current figure.
    m.def("tight_layout",
             [](const py::object& pad, const py::object& hPad,
                const py::object& wPad, const py::object& rect) {
                 PyLayoutTight eng;
                 if (!pad.is_none()) eng.params["pad"] = pad;
                 if (!hPad.is_none()) eng.params["h_pad"] = hPad;
                 if (!wPad.is_none()) eng.params["w_pad"] = wPad;
                 if (!rect.is_none()) eng.params["rect"] = rect;
                 installLayoutEngine(*gcf(), py::cast(eng),
                                     py::kwargs());
             },
             py::arg("pad") = py::none(), py::arg("h_pad") = py::none(),
             py::arg("w_pad") = py::none(),
             py::arg("rect") = py::none());
    m.def("subplots_adjust",
             [](float left, float bottom, float right, float top,
                float wspace, float hspace) {
                 gcf()->fig().subplotsAdjust(left, bottom, right, top,
                                               wspace, hspace);
             },
             py::arg("left") = 0.125f, py::arg("bottom") = 0.11f,
             py::arg("right") = 0.9f, py::arg("top") = 0.88f,
             py::arg("wspace") = 0.2f, py::arg("hspace") = 0.2f);
    m.def("figlegend",
             [](std::string loc) { gcf()->fig().legend(loc); },
             py::arg("loc") = "upper right");
        // ── rc configuration (mpl matplotlib.rc / rcParams) ──
    m.def("rc",
             [](const std::string& group, const py::kwargs& kw) {
                 for (auto [k, v] : kw) {
                     std::string key = k.cast<std::string>();
                     if (!group.empty() &&
                         key.find('.') == std::string::npos)
                         key = group + "." + key;
                     gRcParams->set(
                         key, py::reinterpret_borrow<py::object>(v));
                 }
             },
             py::arg("group") = "",
             "mpl rc(group, **kwargs) — e.g. rc('lines', linewidth=2).");
    m.def("rcdefaults", [] {
                 plot::rc::rcdefaults();
                 gRcParams->clear();
             });
    m.def("rc_context",
             [](const py::kwargs& kw) {
                 auto ctx = std::make_shared<PyStyleContext>(
                     plot::rc::Context{});
                 for (auto [k, v] : kw)
                     gRcParams->set(
                         k.cast<std::string>(),
                         py::reinterpret_borrow<py::object>(v));
                 return ctx;
             });
    m.def("show", [] {
                 // Headless backend: nothing to display — savefig is the
                 // output path (mirrors mpl's Agg backend behavior).
             });
        // ── mpl interactive-mode + event-connection state ──
    m.def("ion", [] { gInteractive = true; },
             "mpl plt.ion() — enable interactive mode.");
    m.def("ioff", [] { gInteractive = false; },
             "mpl plt.ioff() — disable interactive mode.");
    m.def("isinteractive", [] { return gInteractive; },
             "mpl plt.isinteractive().");
    m.def("install_repl_displayhook", [] { gInteractive = true; },
             "mpl plt.install_repl_displayhook() — implies ion().");
    m.def("uninstall_repl_displayhook", [] {},
             "mpl plt.uninstall_repl_displayhook().");
    m.def("pause", [](double) {},
             "mpl plt.pause(interval) — no-op on the headless backend.",
             py::arg("interval"));
    m.def("connect",
             [](const std::string& s, const py::object& func) {
                 // mpl mpl_connect(s, func) → cid. The headless backend
                 // has no event loop, but callbacks are registered and
                 // disconnectable exactly as in matplotlib.
                 const int cid = gNextCid++;
                 gEventCallbacks[cid] = {s, func};
                 return cid;
             },
             py::arg("s"), py::arg("func"),
             "mpl plt.connect(s, func) → callback id.");
    m.def("disconnect",
             [](int cid) {
                 // mpl mpl_disconnect(cid) — unknown cid is a no-op
                 // (mpl deletes from a dict; raises only via its
                 // own bookkeeping).
                 gEventCallbacks.erase(cid);
             },
             py::arg("cid"), "mpl plt.disconnect(cid).");
    m.def("get_backend", [] { return gBackend; },
             "mpl matplotlib.get_backend().");
}

} // namespace vpbind
