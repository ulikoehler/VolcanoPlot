// figure bindings — generated part 01
#pragma once
#include "../common.hpp"
namespace vpbind {
inline void figure_001(py::class_<PyFigure, std::shared_ptr<PyFigure>>& cls_figure_1) {
    cls_figure_1.def("__eq__",
             [](const std::shared_ptr<PyFigure>& a,
                const py::object& other) {
                 try {
                     auto b = other.cast<std::shared_ptr<PyFigure>>();
                     return b && b.get() == a.get();
                 } catch (const py::cast_error&) { return false; }
             },
             py::is_operator());
    cls_figure_1.def("__hash__", [](const std::shared_ptr<PyFigure>& f) {
            return py::hash(py::cast(uintptr_t(f.get())));
        });
    cls_figure_1.def(py::init<uint32_t, uint32_t, float>(),
             py::arg("width") = 800, py::arg("height") = 600,
             py::arg("dpi") = 100.0f);
    cls_figure_1.def(py::init([](std::pair<double, double> figsize, float dpi) {
                 // mpl signature: Figure(figsize=(w_in, h_in), dpi=...)
                 return std::make_shared<PyFigure>(
                     uint32_t(figsize.first * dpi + 0.5),
                     uint32_t(figsize.second * dpi + 0.5), dpi);
             }),
             py::arg("figsize"), py::arg("dpi") = 100.0f);
    cls_figure_1.def_property_readonly("stale",
             [](const PyFigure& f) { return f.fig().stale(); });
        // mpl fig.number — the pyplot manager number (0 if unmanaged).
    cls_figure_1.def_property_readonly("number",
             [](const PyFigure& f) { return f.num_; });
        // mpl fig.get_label()/set_label() — the label used by
        // plt.figure('label') lookup.
    cls_figure_1.def("get_label",
             [](const PyFigure& f) { return f.label_; });
    cls_figure_1.def("set_label",
             [](const std::shared_ptr<PyFigure>& f,
                const std::string& s) {
                 f->label_ = s;
                 for (auto& e : gFigReg)
                     if (e.fig == f) e.label = s;
             },
             py::arg("s"));
    cls_figure_1.def("add_axes",
             [](const std::shared_ptr<PyFigure>& f,
                const py::object& rect, const py::object& projection) {
                 // mpl fig.add_axes([left, bottom, width, height]) in
                 // figure fractions; add_axes() → default full axes.
                 PyAxes ax = rect.is_none()
                     ? wrapAxes(f, f->addAxes())
                     : [&] {
                         auto r = rect.cast<std::vector<float>>();
                         if (r.size() != 4)
                             throw std::invalid_argument(
                                 "add_axes: rect must be [left, bottom, w, h]");
                         return wrapAxes(
                             f, f->addAxesFraction(r[0], r[1], r[2], r[3]));
                     }();
                 if (!projection.is_none())
                     ax.ax->setProjection(projNameFrom(projection));
                 return typedAxes(ax);
             },
             py::arg("rect") = py::none(), py::arg("projection") = py::none());
    cls_figure_1.def("add_axes_fraction",
             [](const std::shared_ptr<PyFigure>& f, float l, float b,
                float w, float h) {
                 return wrapAxes(f, f->addAxesFraction(l, b, w, h));
             },
             py::arg("left"), py::arg("bottom"), py::arg("width"), py::arg("height"));
        // ── mpl fig.add_subplot / subplot_mosaic / colorbar ──
    cls_figure_1.def("add_subplot",
             [](const std::shared_ptr<PyFigure>& f, const py::object& a,
                const py::object& b, const py::object& c,
                const py::object& projection, const py::object& sharex,
                const py::object& sharey) {
                 // mpl fig.add_subplot(gs[i, j]) — a SubplotSpec arg.
                 const PySubplotSpec* ss = nullptr;
                 try { ss = a.cast<const PySubplotSpec*>(); }
                 catch (const py::cast_error&) {}
                 if (ss) {
                     auto ax = wrapAxes(f, f->fig().addAxes(ss->spec));
                     ax.gsKeepAlive = ss->gs;
                     if (!projection.is_none())
                         ax.ax->setProjection(
                             projNameFrom(projection));
                     return typedAxes(ax);
                 }
                 uint32_t nrows, ncols, index;
                 if (a.is_none()) {
                     // mpl: bare add_subplot() == add_subplot(111).
                     nrows = ncols = index = 1;
                 } else if (b.is_none()) {
                     // mpl 3-digit shorthand: add_subplot(231).
                     int code = a.cast<int>();
                     if (code < 100 || code > 999)
                         throw std::invalid_argument(
                             "add_subplot(int) expects a 3-digit code");
                     nrows = uint32_t(code / 100);
                     ncols = uint32_t(code / 10 % 10);
                     index = uint32_t(code % 10);
                 } else {
                     nrows = a.cast<uint32_t>();
                     ncols = b.cast<uint32_t>();
                     index = c.is_none() ? 1u : c.cast<uint32_t>();
                 }
                 if (index < 1 || index > nrows * ncols)
                     throw std::invalid_argument(
                         "add_subplot index out of range");
                 // mpl index is 1-based, row-major. Identical args reuse
                 // the existing axes (mpl add_subplot dedup).
                 uint32_t r = (index - 1) / ncols, col = (index - 1) % ncols;
                 auto ax = subplotAt(f, nrows, ncols, r, col,
                                     projNameFrom(projection));
                 if (!sharex.is_none())
                     ax.ax->shareX(*sharex.cast<PyAxes>().ax);
                 if (!sharey.is_none())
                     ax.ax->shareY(*sharey.cast<PyAxes>().ax);
                 return typedAxes(ax);
             },
             py::arg("nrows") = py::none(),
             py::arg("ncols") = py::none(),
             py::arg("index") = py::none(),
             py::arg("projection") = py::none(),
             py::arg("sharex") = py::none(), py::arg("sharey") = py::none(),
             "mpl fig.add_subplot(111) or add_subplot(nrows, ncols, index).");
    cls_figure_1.def("subplot2grid",
             [](const std::shared_ptr<PyFigure>& f,
                std::pair<uint32_t, uint32_t> shape,
                std::pair<uint32_t, uint32_t> loc, uint32_t rowspan,
                uint32_t colspan) {
                 return wrapAxes(f, f->fig().subplot2grid(shape, loc,
                                                            rowspan,
                                                            colspan));
             },
             py::arg("shape"), py::arg("loc"), py::arg("rowspan") = 1,
             py::arg("colspan") = 1);
        // mpl fig.add_gridspec(rows, cols, **kw) → figure-bound GridSpec.
    cls_figure_1.def("add_gridspec",
             [](std::shared_ptr<PyFigure> f, uint32_t rows,
                uint32_t cols, const py::kwargs& kw)
                 -> std::shared_ptr<PyGridSpec> {
                 auto g = std::make_shared<plot::GridSpec>(rows, cols);
                 auto setF = [&](const char* k, float& v) {
                     if (kw && kw.contains(k) && !kw[k].is_none())
                         v = kw[k].cast<float>();
                 };
                 setF("left", g->left); setF("right", g->right);
                 setF("bottom", g->bottom); setF("top", g->top);
                 setF("wspace", g->wspace); setF("hspace", g->hspace);
                 if (kw && kw.contains("width_ratios") &&
                     !kw["width_ratios"].is_none())
                     g->widthRatios = toFloats(kw["width_ratios"]);
                 if (kw && kw.contains("height_ratios") &&
                     !kw["height_ratios"].is_none())
                     g->heightRatios = toFloats(kw["height_ratios"]);
                 return std::make_shared<PyGridSpec>(
                     PyGridSpec{f, std::move(g), nullptr});
             },
             py::arg("nrows"), py::arg("ncols") = 1);
        // mpl fig.subplots(nrows, ncols, sharex=, sharey=, squeeze=).
    cls_figure_1.def("subplots",
             [](const std::shared_ptr<PyFigure>& f, int nrows, int ncols,
                const py::object& sharex, const py::object& sharey,
                bool squeeze) -> py::object {
                 std::string sx = py::isinstance<py::bool_>(sharex)
                     ? (sharex.cast<bool>() ? "all" : "none")
                     : sharex.cast<std::string>();
                 std::string sy = py::isinstance<py::bool_>(sharey)
                     ? (sharey.cast<bool>() ? "all" : "none")
                     : sharey.cast<std::string>();
                 std::vector<std::vector<plot::Axes*>> grid(
                     nrows, std::vector<plot::Axes*>(ncols));
                 for (int r = 0; r < nrows; ++r)
                     for (int c = 0; c < ncols; ++c)
                         grid[r][c] = f->fig().subplot2grid(
                             {uint32_t(nrows), uint32_t(ncols)},
                             {uint32_t(r), uint32_t(c)});
                 // mpl sharex/sharey: 'all' links every axes to the
                 // first; 'col' shares within a column; 'row' within a
                 // row; 'none'/False independent.
                 if (sx == "all" || sx == "true")
                     for (int r = 0; r < nrows; ++r)
                         for (int c = 0; c < ncols; ++c)
                             if (r || c) grid[r][c]->shareX(*grid[0][0]);
                 if (sy == "all" || sy == "true")
                     for (int r = 0; r < nrows; ++r)
                         for (int c = 0; c < ncols; ++c)
                             if (r || c) grid[r][c]->shareY(*grid[0][0]);
                 if (sx == "col")
                     for (int r = 1; r < nrows; ++r)
                         for (int c = 0; c < ncols; ++c)
                             grid[r][c]->shareX(*grid[0][c]);
                 if (sy == "row")
                     for (int r = 0; r < nrows; ++r)
                         for (int c = 1; c < ncols; ++c)
                             grid[r][c]->shareY(*grid[r][0]);
                 hideSharedTickLabels(grid, sx, sy);
                 // wrapAxes marks each new axes current; restore the
                 // first (mpl sets axes[0] current).
                 std::vector<std::vector<PyAxes>> pax;
                 for (auto& row : grid) {
                     pax.emplace_back();
                     for (auto* a : row)
                         pax.back().push_back(wrapAxes(f, a));
                 }
                 f->currentAx_ = grid[0][0];
                 auto np = py::module_::import("numpy");
                 py::object arr;
                 if (nrows == 1) {
                     py::list l;
                     for (auto& a : pax[0]) l.append(py::cast(a));
                     arr = np.attr("array")(l, py::arg("dtype") =
                                               np.attr("object_"));
                 } else {
                     py::list rows;
                     for (auto& row : pax) {
                         py::list l;
                         for (auto& a : row) l.append(py::cast(a));
                         rows.append(l);
                     }
                     arr = np.attr("array")(rows, py::arg("dtype") =
                                                    np.attr("object_"));
                 }
                 if (!squeeze) return arr;
                 if (nrows == 1 && ncols == 1)
                     return py::cast(pax[0][0]);
                 return np.attr("squeeze")(arr);
             },
             py::arg("nrows") = 1, py::arg("ncols") = 1,
             py::arg("sharex") = false, py::arg("sharey") = false,
             py::arg("squeeze") = true);
    cls_figure_1.def("subplot_mosaic",
             [](const std::shared_ptr<PyFigure>& f,
                const py::object& mosaic) {
                 // mpl accepts "AB;CD" strings, ["AB","CD"] row lists,
                 // or [["A","B"],["C","D"]] cell lists.
                 std::vector<std::vector<std::string>> layout;
                 auto addRow = [](std::vector<std::vector<std::string>>& l,
                                  const std::string& row) {
                     l.emplace_back();
                     for (char ch : row)
                         if (!std::isspace(static_cast<unsigned char>(ch)))
                             l.back().push_back(std::string(1, ch));
                 };
                 if (py::isinstance<py::str>(mosaic)) {
                     std::stringstream ss(mosaic.cast<std::string>());
                     std::string row;
                     while (std::getline(ss, row, ';')) {
                         if (row.find_first_not_of(" \t\n") ==
                             std::string::npos)
                             continue;
                         addRow(layout, row);
                     }
                 } else {
                     for (auto row : py::cast<py::sequence>(mosaic)) {
                         if (py::isinstance<py::str>(row))
                             addRow(layout, row.cast<std::string>());
                         else
                             layout.push_back(
                                 row.cast<std::vector<std::string>>());
                     }
                 }
                 py::dict out;
                 for (auto& [k, v] : f->fig().subplotMosaic(layout))
                     out[py::str(k)] = wrapAxes(f, v);
                 return out;
             },
             py::arg("mosaic"),
             "mpl fig.subplot_mosaic — returns {label: Axes}.");
}

} // namespace vpbind
