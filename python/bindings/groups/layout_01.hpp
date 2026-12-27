// layout bindings — generated part 01
#pragma once
#include "../common.hpp"
namespace vpbind {
inline void layout_001(py::class_<PyGridSpec, std::shared_ptr<PyGridSpec>>& gridSpecCls) {
    gridSpecCls.def(py::init([](uint32_t nrows, uint32_t ncols,
                         const py::object& left, const py::object& right,
                         const py::object& bottom, const py::object& top,
                         const py::object& wspace, const py::object& hspace,
                         const py::object& width_ratios,
                         const py::object& height_ratios,
                         const py::object& figure) {
                 auto g = std::make_shared<plot::GridSpec>(nrows, ncols);
                 auto setF = [](const py::object& v, float& f) {
                     if (!v.is_none()) f = v.cast<float>();
                 };
                 setF(left, g->left); setF(right, g->right);
                 setF(bottom, g->bottom); setF(top, g->top);
                 setF(wspace, g->wspace); setF(hspace, g->hspace);
                 if (!width_ratios.is_none())
                     g->widthRatios = toFloats(width_ratios);
                 if (!height_ratios.is_none())
                     g->heightRatios = toFloats(height_ratios);
                 std::shared_ptr<PyFigure> owner;
                 if (!figure.is_none())
                     owner = figure.cast<std::shared_ptr<PyFigure>>();
                 return std::make_shared<PyGridSpec>(
                     PyGridSpec{owner, g, nullptr});
             }),
             py::arg("nrows"), py::arg("ncols"),
             py::arg("left") = py::none(), py::arg("right") = py::none(),
             py::arg("bottom") = py::none(), py::arg("top") = py::none(),
             py::arg("wspace") = py::none(), py::arg("hspace") = py::none(),
             py::arg("width_ratios") = py::none(),
             py::arg("height_ratios") = py::none(),
             py::arg("figure") = py::none());
    gridSpecCls.def_property_readonly("nrows",
            [](const PyGridSpec& g) { return g.g->rows(); });
    gridSpecCls.def_property_readonly("ncols",
            [](const PyGridSpec& g) { return g.g->cols(); });
    gridSpecCls.def("__len__",
             [](const PyGridSpec& g) { return g.g->rows() * g.g->cols(); });
    gridSpecCls.def("get_geometry",
             [](const PyGridSpec& g) {
                 return py::make_tuple(g.g->rows(), g.g->cols());
             });
    gridSpecCls.def("get_subplot_params",
             [](const PyGridSpec&, const py::object&) {
                 return py::object(py::none());
             },
             py::arg("figure") = py::none());
    gridSpecCls.def_property_readonly("figure",
             [](const PyGridSpec& g) -> py::object {
                 return g.owner ? py::cast(g.owner) : py::none();
             });
        // mpl gs[i] / gs[i, j] / gs[slice, slice] — slices select spans.
    gridSpecCls.def("__getitem__",
             [](const std::shared_ptr<PyGridSpec>& g,
                const py::object& key) {
                 auto normIdx = [](const py::object& k, uint32_t size,
                                   bool isAxis)
                     -> std::pair<uint32_t, uint32_t> {
                     if (py::isinstance<py::slice>(k)) {
                         auto sl = k.cast<py::slice>();
                         size_t start, stop, step, len;
                         if (!sl.compute(size, &start, &stop, &step, &len))
                             throw py::error_already_set();
                         if (len == 0)
                             throw py::index_error(
                                 "GridSpec slice would result in no "
                                 "space allocated for subplot");
                         return {uint32_t(start), uint32_t(stop - 1)};
                     }
                     int i = k.cast<int>();
                     if (i < 0) i += int(size);
                     if (i < 0 || i >= int(size)) {
                         if (isAxis)
                             throw py::index_error("subplot index out of "
                                                   "bounds");
                         throw py::index_error("index out of bounds for "
                                               "GridSpec");
                     }
                     return {uint32_t(i), uint32_t(i)};
                 };
                 uint32_t r0, r1, c0, c1;
                 if (py::isinstance<py::tuple>(key)) {
                     auto t = key.cast<py::tuple>();
                     if (t.size() != 2)
                         throw py::value_error(
                             "Unrecognized subplot spec");
                     auto rr = normIdx(py::reinterpret_borrow<py::object>(
                                           t[0]),
                                       g->g->rows(), true);
                     auto cc = normIdx(py::reinterpret_borrow<py::object>(
                                           t[1]),
                                       g->g->cols(), true);
                     r0 = rr.first; r1 = rr.second;
                     c0 = cc.first; c1 = cc.second;
                 } else {
                     // Flat index: row-major over rows*cols.
                     auto flat = normIdx(key, g->g->rows() * g->g->cols(),
                                         false);
                     r0 = flat.first / g->g->cols();
                     c0 = flat.first % g->g->cols();
                     r1 = flat.second / g->g->cols();
                     c1 = flat.second % g->g->cols();
                 }
                 plot::SubplotSpec s{g->g.get(), r0, c0,
                                   r1 - r0 + 1, c1 - c0 + 1};
                 return PySubplotSpec{g->owner, s, g};
             });
    gridSpecCls.def("subplotspec",
             [](const std::shared_ptr<PyGridSpec>& g, uint32_t row,
                uint32_t col, uint32_t rowspan, uint32_t colspan) {
                 return PySubplotSpec{
                     g->owner,
                     g->g->at(row, col, rowspan, colspan), g};
             },
             py::arg("row"), py::arg("col"), py::arg("rowspan") = 1,
             py::arg("colspan") = 1);
    gridSpecCls.def("get_width_ratios",
             [](const PyGridSpec& g) { return py::cast(g.g->widthRatios); });
    gridSpecCls.def("get_height_ratios",
             [](const PyGridSpec& g) { return py::cast(g.g->heightRatios); });
    gridSpecCls.def("set_width_ratios",
             [](PyGridSpec& g, const py::object& v) {
                 g.g->widthRatios = v.is_none()
                     ? std::vector<float>{} : toFloats(v);
                 if (g.owner) g.owner->fig().markStale();
             },
             py::arg("width_ratios"));
    gridSpecCls.def("set_height_ratios",
             [](PyGridSpec& g, const py::object& v) {
                 g.g->heightRatios = v.is_none()
                     ? std::vector<float>{} : toFloats(v);
                 if (g.owner) g.owner->fig().markStale();
             },
             py::arg("height_ratios"));
    gridSpecCls.def("update",
             [](PyGridSpec& g, const py::kwargs& kw) {
                 auto set = [&](const char* k, float& f) {
                     if (kw && kw.contains(k) && !kw[k].is_none())
                         f = kw[k].cast<float>();
                 };
                 set("left", g.g->left); set("right", g.g->right);
                 set("bottom", g.g->bottom); set("top", g.g->top);
                 set("wspace", g.g->wspace); set("hspace", g.g->hspace);
                 if (g.owner) g.owner->fig().markStale();
             });
        // mpl gs.get_grid_positions(fig) → (bottoms, tops, lefts, rights)
        // in figure fractions.
    gridSpecCls.def("get_grid_positions",
             [](PyGridSpec& g, const py::object& fig) -> py::object {
                 (void)fig;
                 // Resolve in a unit region: figure fractions.
                 plot::Rect2D unit{0, 0, 1000, 1000};
                 py::list bottoms, tops, lefts, rights;
                 for (uint32_t r = 0; r < g.g->rows(); ++r) {
                     auto rect = g.g->cellRect(
                         unit, {g.g.get(), r, 0, 1, g.g->cols()});
                     // pixel → figure fraction (y flipped: y0 is top).
                     tops.append(1.0 - rect.y / 1000.0);
                     bottoms.append(
                         1.0 - (rect.y + rect.height) / 1000.0);
                 }
                 for (uint32_t c = 0; c < g.g->cols(); ++c) {
                     auto rect = g.g->cellRect(
                         unit, {g.g.get(), 0, c, g.g->rows(), 1});
                     lefts.append(rect.x / 1000.0);
                     rights.append((rect.x + rect.width) / 1000.0);
                 }
                 return py::make_tuple(bottoms, tops, lefts, rights);
             },
             py::arg("fig") = py::none());
    gridSpecCls.def("locally_modified_subplot_params", [] { return false; });
    gridSpecCls.def("tight_layout", [](const PyGridSpec&, const py::object&) {},
             py::arg("figure"));
}

inline void layout_002(py::class_<PySubplotParams>& cls_layout_1) {
    cls_layout_1.def_property("left",
             [](const PySubplotParams& p) {
                 return p.owner->fig().grid().left; },
             [](PySubplotParams& p, float v) {
                 p.owner->fig().grid().left = v;
                 p.owner->fig().markStale(); });
    cls_layout_1.def_property("right",
             [](const PySubplotParams& p) {
                 return p.owner->fig().grid().right; },
             [](PySubplotParams& p, float v) {
                 p.owner->fig().grid().right = v;
                 p.owner->fig().markStale(); });
    cls_layout_1.def_property("bottom",
             [](const PySubplotParams& p) {
                 return p.owner->fig().grid().bottom; },
             [](PySubplotParams& p, float v) {
                 p.owner->fig().grid().bottom = v;
                 p.owner->fig().markStale(); });
    cls_layout_1.def_property("top",
             [](const PySubplotParams& p) {
                 return p.owner->fig().grid().top; },
             [](PySubplotParams& p, float v) {
                 p.owner->fig().grid().top = v;
                 p.owner->fig().markStale(); });
    cls_layout_1.def_property("wspace",
             [](const PySubplotParams& p) {
                 return p.owner->fig().grid().wspace; },
             [](PySubplotParams& p, float v) {
                 p.owner->fig().grid().wspace = v;
                 p.owner->fig().markStale(); });
    cls_layout_1.def_property("hspace",
             [](const PySubplotParams& p) {
                 return p.owner->fig().grid().hspace; },
             [](PySubplotParams& p, float v) {
                 p.owner->fig().grid().hspace = v;
                 p.owner->fig().markStale(); });
    cls_layout_1.def("update",
             [](PySubplotParams& p, const py::kwargs& kw) {
                 auto& g = p.owner->fig().grid();
                 auto set = [&](const char* k, float& f) {
                     if (kw && kw.contains(k) && !kw[k].is_none())
                         f = kw[k].cast<float>();
                 };
                 set("left", g.left); set("right", g.right);
                 set("bottom", g.bottom); set("top", g.top);
                 set("wspace", g.wspace); set("hspace", g.hspace);
                 p.owner->fig().markStale();
             });
}

inline void layout_003(py::class_<PySubplotSpec>& cls_layout_2) {
    cls_layout_2.def("get_gridspec",
             [](const PySubplotSpec& s) {
                 return s.gs ? *s.gs
                     : PyGridSpec{s.owner, gridRef(s.owner, s.spec.grid),
                                  nullptr};
             });
    cls_layout_2.def("get_geometry",
             [](const PySubplotSpec& s) {
                 // mpl: (n_rows, n_cols, num1, num2) — 0-based,
                 // num2 inclusive.
                 uint32_t nc = s.spec.grid ? s.spec.grid->cols() : 1;
                 uint32_t num1 = s.spec.row * nc + s.spec.col;
                 uint32_t num2 = (s.spec.row + s.spec.rowSpan - 1) * nc +
                                 s.spec.col + s.spec.colSpan - 1;
                 return py::make_tuple(
                     s.spec.grid ? s.spec.grid->rows() : 1, nc,
                     num1, num2);
             });
    cls_layout_2.def_property_readonly("num1",
             [](const PySubplotSpec& s) {
                 uint32_t nc = s.spec.grid ? s.spec.grid->cols() : 1;
                 return s.spec.row * nc + s.spec.col;
             });
    cls_layout_2.def_property_readonly("num2",
             [](const PySubplotSpec& s) {
                 uint32_t nc = s.spec.grid ? s.spec.grid->cols() : 1;
                 return (s.spec.row + s.spec.rowSpan - 1) * nc +
                        s.spec.col + s.spec.colSpan - 1;
             });
    cls_layout_2.def_property_readonly("rowspan",
             [](const PySubplotSpec& s) {
                 // mpl returns a `range` over the rows spanned.
                 return py::module_::import("builtins")
                     .attr("range")(s.spec.row,
                                    s.spec.row + s.spec.rowSpan);
             });
    cls_layout_2.def_property_readonly("colspan",
             [](const PySubplotSpec& s) {
                 return py::module_::import("builtins")
                     .attr("range")(s.spec.col,
                                    s.spec.col + s.spec.colSpan);
             });
    cls_layout_2.def("is_first_row",
             [](const PySubplotSpec& s) { return s.spec.row == 0; });
    cls_layout_2.def("is_first_col",
             [](const PySubplotSpec& s) { return s.spec.col == 0; });
    cls_layout_2.def("is_last_row",
             [](const PySubplotSpec& s) {
                 return s.spec.grid &&
                        s.spec.row + s.spec.rowSpan ==
                            s.spec.grid->rows();
             });
    cls_layout_2.def("is_last_col",
             [](const PySubplotSpec& s) {
                 return s.spec.grid &&
                        s.spec.col + s.spec.colSpan ==
                            s.spec.grid->cols();
             });
    cls_layout_2.def("get_topmost_subplotspec",
             [](const PySubplotSpec& s) { return s; });
        // mpl SubplotSpec.subgridspec — a nested GridSpec in this cell.
    cls_layout_2.def("subgridspec",
             [](const PySubplotSpec& s, uint32_t nrows, uint32_t ncols,
                const py::kwargs& kw) {
                 auto nested = s.spec.nested(nrows, ncols);
                 auto applyKw = [&](plot::GridSpec& g) {
                     auto setF = [&](const char* k, float& f) {
                         if (kw && kw.contains(k) && !kw[k].is_none())
                             f = kw[k].cast<float>();
                     };
                     setF("left", g.left); setF("right", g.right);
                     setF("bottom", g.bottom); setF("top", g.top);
                     setF("wspace", g.wspace); setF("hspace", g.hspace);
                     if (kw && kw.contains("width_ratios") &&
                         !kw["width_ratios"].is_none())
                         g.widthRatios = toFloats(kw["width_ratios"]);
                     if (kw && kw.contains("height_ratios") &&
                         !kw["height_ratios"].is_none())
                         g.heightRatios = toFloats(kw["height_ratios"]);
                 };
                 applyKw(*nested);
                 // s.gs transitively keeps the whole parent chain alive.
                 return PyGridSpec{s.owner, std::move(nested), s.gs};
             },
             py::arg("nrows"), py::arg("ncols"));
}

} // namespace vpbind
