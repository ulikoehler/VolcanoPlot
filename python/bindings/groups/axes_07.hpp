// axes bindings — generated part 07
#pragma once
#include "../common.hpp"
namespace vpbind {
inline void axes_007(py::class_<PyAxes>& cls_axes_1) {
    cls_axes_1.def("add_collection",
                 [](PyAxes& a, const py::object& coll) -> py::object {
                     plot::IPlot* raw = nullptr;
                     std::shared_ptr<plot::IPlot>* owned = nullptr;
                     if (py::isinstance<PyCollection>(coll)) {
                         auto& c = coll.cast<PyCollection&>();
                         raw = c.scatter; owned = &c.owned;
                     } else if (py::isinstance<PyColl>(coll)) {
                         auto& c = coll.cast<PyColl&>();
                         if (!c.live && c.owned) {
                             // Fresh collection never added: move the
                             // unique_ptr into the axes and track it live.
                             std::shared_ptr<plot::IPlot> sp(
                                 std::move(c.owned));
                             c.live = static_cast<plot::Collection*>(
                                 a.ax->addPlot(sp));
                             c.ax = a.ax;
                             c.owner = a.owner;
                             return coll;
                         }
                         raw = c.live; owned = &c.ownedPlot;
                     } else if (py::isinstance<PyImage>(coll)) {
                         auto& i = coll.cast<PyImage&>();
                         raw = i.img; owned = &i.owned;
                     } else {
                         throw py::type_error(
                             "add_collection expects a Collection artist");
                     }
                     if (owned && *owned) {
                         raw = a.ax->addPlot(*owned);
                         owned->reset();
                     } else if (raw && raw->owner() &&
                                raw->owner() != a.ax) {
                         if (auto o = raw->owner()->removePlot(raw))
                             raw = a.ax->addPlot(std::move(o));
                     }
                     return coll;
                 },
                 py::arg("collection"));
    cls_axes_1.def("add_image",
                 [](PyAxes& a, PyImage& i) -> PyImage {
                     if (i.owned) {
                         i.img = a.ax->addPlot(i.owned);
                         i.owned.reset();
                     } else if (i.img->owner() && i.img->owner() != a.ax) {
                         if (auto o = i.img->owner()->removePlot(i.img))
                             i.img = a.ax->addPlot(std::move(o));
                     }
                     return i;
                 },
                 py::arg("image"));
    cls_axes_1.def("add_container",
                 [](PyAxes& a, PyBarContainer& b) -> PyBarContainer {
                     if (b.owned) {
                         b.plot = a.ax->addPlot(b.owned);
                         b.owned.reset();
                     } else if (b.plot->owner() && b.plot->owner() != a.ax) {
                         if (auto o = b.plot->owner()->removePlot(b.plot))
                             b.plot = a.ax->addPlot(std::move(o));
                     }
                     a.owner->containers_[a.ax].append(py::cast(b));
                     return b;
                 },
                 py::arg("container"));
    cls_axes_1.def("add_table",
                 [](PyAxes& a, PyTable& t) -> PyTable {
                     if (t.owned) {
                         t.plot = a.ax->addPlot(t.owned);
                         t.owned.reset();
                     } else if (t.plot->owner() && t.plot->owner() != a.ax) {
                         if (auto o = t.plot->owner()->removePlot(t.plot))
                             t.plot = a.ax->addPlot(std::move(o));
                     }
                     a.owner->tables_[a.ax].append(py::cast(t));
                     return t;
                 },
                 py::arg("table"));
    cls_axes_1.def("add_artist",
                 [](PyAxes& a, const py::object& artist) -> py::object {
                     // mpl Axes.add_artist — Line2D/Collection/Image/Patch/
                     // Text all land on the artist list.
                     if (py::isinstance<PyLine2D>(artist)) {
                         auto& l = artist.cast<PyLine2D&>();
                         if (l.owned) {
                             l.line = static_cast<plot::LinePlot*>(
                                 a.ax->addPlot(l.owned));
                             l.owned.reset();
                         }
                         return artist;
                     }
                     if (py::isinstance<PyText>(artist)) {
                         auto& t = artist.cast<PyText&>();
                         if (t.ax == a.ax) {
                             t.t->detached = false;
                             t.t->visible = true;
                         } else {
                             auto copy = *t.t;
                             copy.detached = false;
                             copy.visible = true;
                             a.ax->texts().push_back(std::move(copy));
                             t.ax = a.ax;
                             t.t = &a.ax->texts().back();
                             a.ax->touch();
                         }
                         return artist;
                     }
                     // mpl offsetbox anchored artists land on dedicated
                     // slots (anchoredTexts / sizeBars).
                     if (py::isinstance<PyAnchoredText>(artist)) {
                         auto& t = artist.cast<PyAnchoredText&>();
                         if (auto* at = t.at()) {
                             at->detached = false;
                         } else {
                             plot::AnchoredText nat;
                             nat.text = flattenOffsetbox(t.txt);
                             nat.loc = t.loc;
                             nat.pad = t.pad;
                             nat.borderpad = t.borderpad;
                             nat.frameon = t.frameon;
                             if (auto f = offsetboxFont(t.txt)) {
                                 nat.font = *f;
                                 nat.fontSize = f->size;
                             }
                             a.ax->anchoredTexts().push_back(std::move(nat));
                             t.ax = a.ax;
                             t.index = a.ax->anchoredTexts().size() - 1;
                             t.owner = a.owner;
                             a.ax->touch();
                         }
                         return artist;
                     }
                     if (py::isinstance<PyAnchoredSizeBar>(artist)) {
                         auto& h = artist.cast<PyAnchoredSizeBar&>();
                         if (auto* sb = h.sb()) {
                             sb->detached = false;
                         } else {
                             a.ax->sizeBars().push_back(h.pending);
                             h.ax = a.ax;
                             h.index = a.ax->sizeBars().size() - 1;
                             h.owner = a.owner;
                             a.ax->touch();
                         }
                         return artist;
                     }
                     if (py::isinstance<PyAnchoredOffsetbox>(artist)) {
                         auto& b = artist.cast<PyAnchoredOffsetbox&>();
                         if (auto* at = anchoredTextSlot(b)) {
                             at->detached = false;
                         } else {
                             plot::AnchoredText nat;
                             nat.text = flattenOffsetbox(b.child);
                             nat.loc = b.loc;
                             nat.pad = b.pad;
                             nat.borderpad = b.borderpad;
                             nat.frameon = b.frameon;
                             if (auto f = offsetboxFont(b.child)) {
                                 nat.font = *f;
                                 nat.fontSize = f->size;
                             }
                             a.ax->anchoredTexts().push_back(std::move(nat));
                             b.ax = a.ax;
                             b.atIndex =
                                 a.ax->anchoredTexts().size() - 1;
                             b.owner = a.owner;
                             a.ax->touch();
                         }
                         return artist;
                     }
                     // Generic IPlot-backed artists.
                     if (auto* p = mappableFrom(artist)) {
                         if (p->owner() && p->owner() != a.ax) {
                             if (auto o = p->owner()->removePlot(p))
                                 p = a.ax->addPlot(std::move(o));
                         } else if (!p->owner()) {
                             // detached: ownership lives on the handle
                             if (py::isinstance<PyCollection>(artist))
                                 a.ax->addPlot(
                                     artist.cast<PyCollection&>().owned);
                             else if (py::isinstance<PyImage>(artist))
                                 a.ax->addPlot(artist.cast<PyImage&>().owned);
                             else if (py::isinstance<PyArtist>(artist))
                                 a.ax->addPlot(artist.cast<PyArtist&>().owned);
                             else if (py::isinstance<PyColl>(artist))
                                 a.ax->addPlot(
                                     artist.cast<PyColl&>().ownedPlot);
                         }
                         return artist;
                     }
                     throw py::type_error(
                         "add_artist expects an Artist (Line2D, Collection, "
                         "Text, Image, ...)");
                 },
                 py::arg("artist"));
    cls_axes_1.def_property_readonly("containers",
                 [](PyAxes& a) {
                     auto it = a.owner->containers_.find(a.ax);
                     return it == a.owner->containers_.end()
                                ? py::list() : it->second;
                 });
    cls_axes_1.def_property_readonly("tables",
                 [](PyAxes& a) {
                     auto it = a.owner->tables_.find(a.ax);
                     return it == a.owner->tables_.end()
                                ? py::list() : it->second;
                 });
            // ── mpl dict-style artist update ──
    cls_axes_1.def("properties",
                 [](const PyAxes& a) {
                     py::dict d;
                     d["alpha"] = a.ax->alpha() ? py::object(py::float_(*a.ax->alpha()))
                                                : py::object(py::none());
                     d["label"] = a.ax->label();
                     d["visible"] = a.ax->visible();
                     d["zorder"] = a.ax->zorder();
                     d["animated"] = a.ax->animated();
                     d["rasterized"] = a.ax->rasterized();
                     d["url"] = a.ax->url();
                     d["gid"] = a.ax->gid();
                     return d;
                 });
    cls_axes_1.def("update",
                 [](PyAxes& a, const py::dict& props) {
                     for (auto [k, v] : props) {
                         auto key = k.cast<std::string>();
                         if (key == "alpha")
                             a.ax->setAlpha(v.is_none()
                                 ? std::optional<float>{}
                                 : std::optional<float>(v.cast<float>()));
                         else if (key == "label")
                             a.ax->setLabel(v.cast<std::string>());
                         else if (key == "visible")
                             a.ax->setVisible(v.cast<bool>());
                         else if (key == "zorder")
                             a.ax->setZorder(v.cast<float>());
                         else if (key == "animated")
                             a.ax->setAnimated(v.cast<bool>());
                         else if (key == "rasterized")
                             a.ax->setRasterized(v.cast<bool>());
                         else if (key == "url")
                             a.ax->setUrl(v.cast<std::string>());
                         else if (key == "gid")
                             a.ax->setGid(v.cast<std::string>());
                         else
                             throw py::attribute_error(
                                 "Axes has no property '" + key + "'");
                     }
                 },
                 py::arg("props"));
    cls_axes_1.def("update_from",
                 [](PyAxes& a, const PyAxes& o) {
                     a.ax->setAlpha(o.ax->alpha());
                     a.ax->setLabel(o.ax->label());
                     a.ax->setVisible(o.ax->visible());
                     a.ax->setZorder(o.ax->zorder());
                     a.ax->setAnimated(o.ax->animated());
                     a.ax->setRasterized(o.ax->rasterized());
                     a.ax->setUrl(o.ax->url());
                     a.ax->setGid(o.ax->gid());
                 },
                 py::arg("other"));
    cls_axes_1.def("xaxis_inverted",
                 [](const PyAxes& a) {
                     return a.ax->viewport().x.min > a.ax->viewport().x.max;
                 });
    cls_axes_1.def("yaxis_inverted",
                 [](const PyAxes& a) {
                     return a.ax->viewport().y.min > a.ax->viewport().y.max;
                 });
    cls_axes_1.def("has_data",
                 [](const PyAxes& a) { return !a.ax->plots().empty(); });
            // ── mpl autoscale API ──
    cls_axes_1.def("relim",
                 [](PyAxes& a, bool visibleOnly) {
                     a.ax->relim(visibleOnly); a.ax->touch();
                 },
                 py::arg("visible_only") = false);
    cls_axes_1.def("autoscale_view",
                 [](PyAxes& a, const py::object& tight, bool scalex,
                    bool scaley) {
                     a.ax->autoscaleView(
                         tight.is_none() ? std::optional<bool>{}
                                         : std::optional<bool>(tight.cast<bool>()),
                         scalex, scaley);
                 },
                 py::arg("tight") = py::none(), py::arg("scalex") = true,
                 py::arg("scaley") = true);
    cls_axes_1.def("autoscale",
                 [](PyAxes& a, const py::object& enable,
                    const std::string& axis, const py::object& tight) {
                     a.ax->autoscale(
                         enable.is_none() ? std::optional<bool>{}
                                          : std::optional<bool>(enable.cast<bool>()),
                         axis,
                         tight.is_none() ? std::optional<bool>{}
                                         : std::optional<bool>(tight.cast<bool>()));
                 },
                 py::arg("enable") = true, py::arg("axis") = "both",
                 py::arg("tight") = py::none());
    cls_axes_1.def("set_autoscalex_on",
                 [](PyAxes& a, bool v) { a.ax->setAutoscalexOn(v); });
}

} // namespace vpbind
