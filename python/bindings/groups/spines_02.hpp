// spines bindings — generated part 02
#pragma once
#include "../common.hpp"
namespace vpbind {
inline void spines_003(py::class_<PySpines>& cls_spines_2, py::module_& m) {
    cls_spines_2.def("__getitem__",
             [](PySpines& sp, const py::object& key) -> py::object {
                 if (py::isinstance<py::list>(key)) {
                     std::vector<std::string> ks;
                     std::vector<std::string> missing;
                     for (auto k : key) {
                         auto s = k.cast<std::string>();
                         if (!spHasSide(sp, s))
                             missing.push_back(s);
                         ks.push_back(s);
                     }
                     if (!missing.empty())
                         throw py::key_error(missing.front());
                     PySpinesProxy p;
                     p.owner = sp.owner; p.ax = sp.ax;
                     p.subset = ks; p.proxy = true;
                     if (sp.ax == nullptr)
                         for (auto& s : ks)
                             if (sp.standalone.contains(s.c_str()))
                                 p.standalone[s.c_str()] =
                                     sp.standalone[s.c_str()];
                     return py::cast(p);
                 }
                 if (py::isinstance<py::tuple>(key))
                     throw std::invalid_argument(
                         "Multiple spines must be passed as a single "
                         "list");
                 if (py::isinstance<py::slice>(key)) {
                     auto sl = key.cast<py::slice>();
                     Py_ssize_t start, stop, step, len;
                     if (!sl.compute(Py_ssize_t(sp.sides().size()),
                                     &start, &stop, &step, &len))
                         throw py::error_already_set();
                     if (step != 1 || len != Py_ssize_t(sp.sides().size()))
                         throw std::invalid_argument(
                             "Spines does not support slicing except "
                             "for the fully open slice [:] to access "
                             "all spines.");
                     PySpinesProxy p;
                     p.owner = sp.owner; p.ax = sp.ax;
                     p.standalone = sp.standalone; p.proxy = true;
                     return py::cast(p);
                 }
                 auto s = key.cast<std::string>();
                 if (sp.ax == nullptr) {
                     if (!sp.standalone.contains(s.c_str()))
                         throw py::key_error(s);
                     return py::reinterpret_borrow<py::object>(
                         sp.standalone[s.c_str()]);
                 }
                 auto& ex = spinesExtraMap()[sp.ax];
                 bool inSubset = sp.subset.empty() ||
                     std::ranges::find(sp.subset, s) != sp.subset.end();
                 if (!inSubset) throw py::key_error(s);
                 if (ex.custom.contains(s.c_str()))
                     return py::reinterpret_borrow<py::object>(
                         ex.custom[s.c_str()]);
                 if (ex.removed.count(s) ||
                     !spHasSide(sp, s))
                     throw py::key_error(s);
                 return py::cast(PySpine{sp.owner, sp.ax, s, s});
             });
    cls_spines_2.def("__setitem__",
             [](PySpines& sp, const std::string& key,
                const py::object& value) {
                 if (sp.ax == nullptr) {
                     sp.standalone[key.c_str()] = value;
                     return;
                 }
                 auto& ex = spinesExtraMap()[sp.ax];
                 ex.removed.erase(key);
                 static const std::set<std::string> kSides =
                     {"left", "right", "bottom", "top"};
                 if (kSides.count(key)) {
                     // Re-adding a standard side restores it; a
                     // PySpine bound to the same side stays native.
                     sp.ax->setSpineVisible(key, true);
                     if (!(py::isinstance<PySpine>(value) &&
                           value.cast<PySpine>().ax == sp.ax &&
                           value.cast<PySpine>().side == key))
                         ex.custom[key.c_str()] = value;
                     else if (ex.custom.contains(key.c_str()))
                         ex.custom.attr("__delitem__")(key);
                 } else {
                     ex.custom[key.c_str()] = value;
                 }
             });
    cls_spines_2.def("__delitem__",
             [](PySpines& sp, const std::string& key) {
                 if (sp.ax == nullptr) {
                     if (!sp.standalone.contains(key.c_str()))
                         throw py::key_error(key);
                     sp.standalone.attr("__delitem__")(key);
                     return;
                 }
                 auto& ex = spinesExtraMap()[sp.ax];
                 if (ex.custom.contains(key.c_str())) {
                     ex.custom.attr("__delitem__")(key);
                     return;
                 }
                 if (!spHasSide(sp, key))
                     throw py::key_error(key);
                 ex.removed.insert(key);
                 sp.ax->setSpineVisible(key, false);
             });
    cls_spines_2.def("__iter__",
             [](PySpines& sp) {
                 py::list ks;
                 for (auto& s : sp.sides()) ks.append(s);
                 return ks.attr("__iter__")();
             });
    cls_spines_2.def("__len__",
             [](PySpines& sp) { return sp.sides().size(); });
    cls_spines_2.def("__contains__",
             [](PySpines& sp, const std::string& key) {
                 return spHasSide(sp, key);
             });
    cls_spines_2.def("keys", [](PySpines& sp) {
                 py::list ks;
                 for (auto& s : sp.sides()) ks.append(s);
                 return ks;
             });
    cls_spines_2.def("values", [](PySpines& sp) {
                 py::list vs;
                 auto m = py::cast(sp);
                 for (auto& s : sp.sides()) vs.append(m[s.c_str()]);
                 return vs;
             });
    cls_spines_2.def("items", [](PySpines& sp) {
                 py::list vs;
                 auto m = py::cast(sp);
                 for (auto& s : sp.sides())
                     vs.append(py::make_tuple(s, m[s.c_str()]));
                 return vs;
             });
    cls_spines_2.def("get", [](PySpines& sp, const std::string& key,
                       const py::object& def) -> py::object {
                 if (spHasSide(sp, key))
                     return py::cast(sp).attr("__getitem__")(key);
                 return def;
             }, py::arg("key"), py::arg("default") = py::none());
    cls_spines_2.def("pop", [](PySpines& sp, const std::string& key,
                       const py::object& def) -> py::object {
                 if (!spHasSide(sp, key)) {
                     if (def.is_none()) throw py::key_error(key);
                     return def;
                 }
                 auto v = py::cast(sp).attr("__getitem__")(key);
                 py::cast(sp).attr("__delitem__")(key);
                 return v;
             }, py::arg("key"), py::arg("default") = py::none());
    cls_spines_2.def("popitem", [](PySpines& sp) {
                 auto ks = sp.sides();
                 if (ks.empty()) throw py::key_error("popitem(): empty");
                 auto& k = ks.back();
                 auto m = py::cast(sp);
                 auto v = m.attr("__getitem__")(k);
                 m.attr("__delitem__")(k);
                 return py::make_tuple(k, v);
             });
    cls_spines_2.def("setdefault", [](PySpines& sp, const std::string& key,
                              const py::object& def) -> py::object {
                 auto m = py::cast(sp);
                 if (!spHasSide(sp, key)) {
                     m.attr("__setitem__")(key,
                         def.is_none() ? py::none() : def);
                     return def.is_none() ? py::none() : def;
                 }
                 return m.attr("__getitem__")(key);
             }, py::arg("key"), py::arg("default") = py::none());
    cls_spines_2.def("update", [](PySpines& sp, const py::dict& d) {
                 auto m = py::cast(sp);
                 for (auto [k, v] : d)
                     m.attr("__setitem__")(k, v);
             }, py::arg("other"));
    cls_spines_2.def("clear", [](PySpines& sp) {
                 auto m = py::cast(sp);
                 for (auto& s : sp.sides()) m.attr("__delitem__")(s);
             });
    cls_spines_2.def_static("from_dict",
             [](const py::dict& d) {
                 PySpines sp{nullptr, nullptr, {}, py::dict(d), false};
                 return sp;
             }, py::arg("d"));
    cls_spines_2.def(py::init([](const py::kwargs& kw) {
                 PySpines sp{nullptr, nullptr, {}, py::dict(), false};
                 if (kw)
                     for (auto [k, v] : kw)
                         sp.standalone[py::cast<std::string>(k).c_str()]
                             = py::reinterpret_borrow<py::object>(v);
                 return sp;
             }));
}

inline void spines_004(py::class_<PySpinesProxy>& cls_spines_3) {
    cls_spines_3.def(py::init([](const py::object& spine_dict) {
                 PySpinesProxy p;
                 if (py::isinstance<PySpines>(spine_dict)) {
                     auto s = spine_dict.cast<PySpines>();
                     p.owner = s.owner; p.ax = s.ax;
                     p.standalone = s.standalone;
                     p.subset = s.sides();
                     p.proxy = true;
                 } else if (py::isinstance<py::dict>(spine_dict)) {
                     p.standalone = spine_dict.cast<py::dict>();
                     p.proxy = true;
                 }
                 return p;
             }), py::arg("spine_dict"));
    cls_spines_3.def("__getitem__", [](PySpinesProxy& p, const py::object& k) {
                 return py::cast(static_cast<PySpines&>(p))
                     .attr("__getitem__")(k);
             });
    cls_spines_3.def("__len__", [](PySpinesProxy& p) {
                 return p.sides().size();
             });
    cls_spines_3.def("__iter__", [](PySpinesProxy& p) {
                 py::list ks;
                 for (auto& s : p.sides()) ks.append(s);
                 return ks.attr("__iter__")();
             });
    cls_spines_3.def("__contains__", [](PySpinesProxy& p, const std::string& k) {
                 return spHasSide(p, k);
             });
}

inline void spines_005(py::module_& m) {
    // mpl matplotlib.spines submodule.
    {
        auto sm = m.def_submodule("spines");
        sm.attr("Spine") = m.attr("Spine");
        sm.attr("Spines") = m.attr("Spines");
        sm.attr("SpinesProxy") = m.attr("SpinesProxy");
        sm.attr("Spine").attr("arc_spine") =
            m.attr("Spine").attr("arc_spine");
        // mpl: Spines is a collections.abc.MutableMapping.
        py::exec(R"PY(
import collections.abc as _vp_sp_abc
_vp_sp_abc.MutableMapping.register(Spines)
del _vp_sp_abc
)PY", sm.attr("__dict__"));
    }
}

} // namespace vpbind
