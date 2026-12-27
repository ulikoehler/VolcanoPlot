// axes bindings — generated part 14
#pragma once
#include "../common.hpp"
namespace vpbind {
inline void axes_014(py::class_<PyAxes>& cls_axes_1) {
    cls_axes_1.def("secondary_yaxis",
                 [](PyAxes& a, const std::string& location,
                    py::object functions, const std::string& label) {
                     auto seq = functions.cast<py::sequence>();
                     if (seq.size() != 2)
                         throw std::invalid_argument(
                             "secondary_yaxis: functions=(fwd, inv)");
                     py::function forward = seq[0].cast<py::function>(),
                                  inverse = seq[1].cast<py::function>();
                     auto fwd = [forward](float v) {
                         py::gil_scoped_acquire gil;
                         return forward(v).cast<float>();
                     };
                     auto inv = [inverse](float v) {
                         py::gil_scoped_acquire gil;
                         return inverse(v).cast<float>();
                     };
                     a.ax->secondaryYaxis(fwd, inv, label);
                 },
                 py::arg("location"), py::arg("functions"),
                 py::arg("label") = "");

            // mpl ax.add_patch: copies the patch spec into a one-element
            // PatchCollection and returns a live handle.
    cls_axes_1.def("add_patch",
                 [](PyAxes& a, PyPatch& p) -> py::object {
                     // mpl ConnectionPatch/Shadow resolve their coordinate
                     // spaces when the patch joins an axes.
                     resolvePatchPlacement(a, p);
                     auto coll = std::make_unique<plot::PatchCollection>(
                         std::vector<plot::Patch>{p.spec});
                     auto* raw = coll.get();
                     a.ax->addPlot(std::move(coll));
                     a.ax->touch();
                     p.owner = a.owner;
                     p.ax = a.ax;
                     p.coll = raw;
                     p.live = &raw->patches.back();
                     return py::cast(&p,
                                     py::return_value_policy::reference);
                 },
                 py::arg("patch"));
            // mpl ax.add_collection: takes ownership of the collection.
    cls_axes_1.def("add_collection",
                 [](PyAxes& a, PyColl& c) -> py::object {
                     if (!c.owned)
                         throw std::runtime_error(
                             "collection already added to an axes");
                     c.live = static_cast<plot::Collection*>(
                         a.ax->addPlot(std::move(c.owned)));
                     c.owner = a.owner;
                     c.ax = a.ax;
                     a.ax->touch();
                     return py::cast(&c,
                                     py::return_value_policy::reference);
                 },
                 py::arg("collection"));

            // ── mpl ax.barbs: wind barbs (x, y, u, v) ──
    cls_axes_1.def("barbs",
                 [](PyAxes& a, const py::object& x, const py::object& y,
                    const py::object& u, const py::object& v,
                    float length, bool flip, const py::object& color,
                    float linewidth, bool rounding, const std::string& label) {
                     plot::BarbsConfig cfg;
                     cfg.length = length; cfg.flip = flip;
                     cfg.lineWidth = linewidth * pt2px(*a.ax);
                     cfg.rounding = rounding;
                     cfg.label = label;
                     if (auto c = parseColor(color); c.a > 0) cfg.color = c;
                     // mpl barbs accepts 1D or 2D x/y/u/v — 2D flattens
                     // row-major, 1D x/y + 2D u/v expands to a meshgrid.
                     auto [uv, ud] = flat2d(u);
                     auto [vv, vd] = flat2d(v);
                     if (ud != vd)
                         throw std::invalid_argument(
                             "u and v shapes differ");
                     auto [nru, ncu] = ud;
                     auto [xf, xd] = flat2d(x);
                     auto [yf, yd] = flat2d(y);
                     std::vector<float> xv, yv;
                     if (xd == ud && yd == ud) {
                         xv = std::move(xf);
                         yv = std::move(yf);
                     } else {
                         xv = std::move(xf);
                         yv = std::move(yf);
                         if (nru > 1 && xv.size() == ncu &&
                             yv.size() == nru) {
                             std::vector<float> xe, ye;
                             for (uint32_t j = 0; j < nru; ++j)
                                 for (uint32_t i = 0; i < ncu; ++i) {
                                     xe.push_back(xv[i]);
                                     ye.push_back(yv[j]);
                                 }
                             xv = std::move(xe);
                             yv = std::move(ye);
                         }
                     }
                     auto* p = a.ax->addPlot(
                         std::make_unique<plot::BarbsPlot>(
                             std::move(xv), std::move(yv), std::move(uv),
                             std::move(vv), cfg));
                     a.ax->touch();
                     return wrapArtist(a.owner, a.ax, p);
                 },
                 py::arg("x"), py::arg("y"), py::arg("u"), py::arg("v"),
                 py::arg("length") = 7.0f, py::arg("flip") = false,
                 py::arg("color") = py::none(), py::arg("linewidth") = 1.0f,
                 py::arg("rounding") = false, py::arg("label") = "");
            // mpl ax.broken_barh(xranges, yrange): xranges=[(x0,dx),...]
            // sharing one (y, height) range — or per-segment yrange list.
    cls_axes_1.def("broken_barh",
                 [](PyAxes& a, const py::object& xranges,
                    const py::object& yrange, const py::object& facecolors,
                    const py::object& edgecolor, const std::string& label) {
                     auto yrs = [&]() -> std::vector<std::pair<float,float>> {
                         auto first = yrange.cast<py::sequence>();
                         if (first.size() == 2 &&
                             (py::isinstance<py::float_>(first[0]) ||
                              py::isinstance<py::int_>(first[0])))
                             return {first.cast<std::pair<float,float>>()};
                         std::vector<std::pair<float,float>> out;
                         for (auto item : first)
                             out.push_back(
                                 item.cast<std::pair<float,float>>());
                         return out;
                     }();
                     auto xr = xranges.cast<
                         std::vector<std::pair<float,float>>>();
                     std::vector<plot::BarHSegment> segs;
                     segs.reserve(xr.size());
                     for (size_t i = 0; i < xr.size(); ++i) {
                         auto [y, h] = yrs[i % yrs.size()];
                         segs.push_back({xr[i].first, xr[i].second, y, h});
                     }
                     plot::BrokenBarHConfig cfg;
                     cfg.label = label;
                     if (!facecolors.is_none()) {
                         if (py::isinstance<py::str>(facecolors))
                             cfg.color = parseColor(facecolors);
                         else for (auto item : facecolors.cast<py::sequence>())
                             cfg.colors.push_back(
                                 parseColor(item.cast<py::object>()));
                     }
                     if (auto c = parseColor(edgecolor); c.a > 0)
                         cfg.edgeColor = c;
                     auto* p = a.ax->addPlot(
                         std::make_unique<plot::BrokenBarHPlot>(
                             std::move(segs), cfg));
                     a.ax->touch();
                     return wrapArtist(a.owner, a.ax, p);
                 },
                 py::arg("xranges"), py::arg("yrange"),
                 py::arg("facecolors") = py::none(),
                 py::arg("edgecolor") = py::none(), py::arg("label") = "");
            // mpl ax.bar_label: value labels on bars. Accepts the
            // BarContainer returned by ax.bar/barh, or explicit x/heights.
    cls_axes_1.def("bar_label",
                 [](PyAxes& a, const py::object& container,
                    const py::object& heights,
                    float baseline, const std::string& fmt,
                    const std::string& label_type, float padding,
                    const py::object& color, bool horizontal,
                    const py::object& labels) {
                     plot::BarLabelConfig cfg;
                     cfg.fmt = fmt; cfg.padding = padding;
                     cfg.horizontal = horizontal;
                     cfg.position =
                         label_type == "center" || label_type == "centre"
                             ? plot::BarLabelPosition::Center
                             : plot::BarLabelPosition::Edge;
                     if (auto c = parseColor(color); c.a > 0) cfg.color = c;
                     if (!labels.is_none())
                         cfg.labels = labels.cast<std::vector<std::string>>();
                     std::vector<float> xv, hv;
                     if (py::isinstance<PyBarContainer>(container)) {
                         const auto& bc = container.cast<PyBarContainer>();
                         xv = bc.x; hv = bc.heights;
                         baseline = bc.baseline;
                         cfg.horizontal = bc.horizontal;
                     } else {
                         xv = toFloats(container);
                         hv = toFloats(heights);
                     }
                     auto* p = a.ax->addPlot(
                         std::make_unique<plot::BarLabelPlot>(
                             std::move(xv), std::move(hv), baseline, cfg));
                     a.ax->touch();
                     py::list out;
                     out.append(wrapArtist(a.owner, a.ax, p));
                     return out;
                 },
                 py::arg("container"), py::arg("heights") = py::none(),
                 py::arg("baseline") = 0.0f,
                 py::arg("fmt") = "", py::arg("label_type") = "edge",
                 py::arg("padding") = 3.0f, py::arg("color") = py::none(),
                 py::arg("horizontal") = false,
                 py::arg("labels") = py::none());
            // mpl ax.table(cellText=, rowLabels=, colLabels=, loc=,
            // cellColours=, cellLoc=, colWidths=, rowColours=, colColours=).
            // Per-cell text alignment isn't modeled — cells render centered.
    cls_axes_1.def("table",
                 [](PyAxes& a, const py::object& cellText,
                    const py::object& rowLabels, const py::object& colLabels,
                    const std::string& loc, const py::object& cellColours,
                    const py::object& rowColours,
                    const py::object& colColours, const py::kwargs& kw) {
                     std::vector<std::vector<std::string>> cells;
                     if (!cellText.is_none())
                         for (auto row : cellText.cast<py::sequence>()) {
                             std::vector<std::string> r;
                             for (auto c : row.cast<py::sequence>())
                                 r.push_back(py::str(c));
                             cells.push_back(std::move(r));
                         }
                     auto& t = a.ax->table(std::move(cells), loc);
                     if (!rowLabels.is_none())
                         t.rowLabels =
                             rowLabels.cast<std::vector<std::string>>();
                     if (!colLabels.is_none())
                         t.colLabels =
                             colLabels.cast<std::vector<std::string>>();
                     if (!cellColours.is_none()) {
                         for (auto row : cellColours.cast<py::sequence>()) {
                             std::vector<plot::Color> r;
                             for (auto c : row.cast<py::sequence>())
                                 r.push_back(parseColor(
                                     c.cast<py::object>()));
                             t.cellColors.push_back(std::move(r));
                         }
                     }
                     auto labelCols = [&](const py::object& seq) {
                         if (!seq.is_none()) {
                             auto v = seq.cast<py::sequence>();
                             if (v.size() > 0)
                                 t.labelColor = parseColor(
                                     v[0].cast<py::object>());
                         }
                     };
                     labelCols(rowColours);
                     labelCols(colColours);
                     // cellLoc/rowLoc/colLoc/colWidths/edges accepted via
                     // kwargs for signature parity (renderer centers text).
                     a.ax->touch();
                     PyTable pt{a.owner, a.ax, &t};
                     a.owner->tables_[a.ax].append(py::cast(pt));
                     return pt;
                 },
                 py::arg("cellText") = py::none(),
                 py::arg("rowLabels") = py::none(),
                 py::arg("colLabels") = py::none(), py::arg("loc") = "bottom",
                 py::arg("cellColours") = py::none(),
                 py::arg("rowColours") = py::none(),
                 py::arg("colColours") = py::none());
            // wordcloud-package equivalent: words = dict or [(w, weight)].
    cls_axes_1.def("wordcloud",
                 [](PyAxes& a, const py::object& words,
                    const py::kwargs& kw) {
                     std::vector<std::pair<std::string, double>> ws;
                     if (py::isinstance<py::dict>(words)) {
                         for (auto& [k, v] : words.cast<py::dict>())
                             ws.emplace_back(k.cast<std::string>(),
                                             v.cast<double>());
                     } else {
                         for (auto item : words.cast<py::sequence>()) {
                             auto p = item.cast<
                                 std::pair<std::string, double>>();
                             ws.push_back(p);
                         }
                     }
                     auto& wc = a.ax->wordcloud(std::move(ws));
                     for (auto& [k, v] : kw) {
                         auto key = k.cast<std::string>();
                         if (key == "min_font_scale")
                             wc.minFontScale = v.cast<float>();
                         else if (key == "max_font_scale")
                             wc.maxFontScale = v.cast<float>();
                         else if (key == "rotation_ratio" ||
                                  key == "prefer_horizontal")
                             wc.rotationRatio = v.cast<float>();
                         else if (key == "max_words")
                             wc.maxWords = v.cast<uint32_t>();
                         else if (key == "seed")
                             wc.seed = v.cast<uint32_t>();
                         else if (key == "margin")
                             wc.margin = v.cast<float>();
                         else if (key == "log_scale")
                             wc.logScale = v.cast<bool>();
                         else if (key == "colormap" || key == "cmap") {
                             auto name = v.cast<std::string>();
                             if (!name.empty())
                                 wc.cmap = &plot::Colormap::byName(name);
                         }
                     }
                     a.ax->touch();
                 },
                 py::arg("words"));
            // networkx.draw equivalent: ax.network(n, edges, layout=...).
}

} // namespace vpbind
