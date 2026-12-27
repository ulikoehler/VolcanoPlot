// units bindings — generated part 01
#pragma once
#include "../common.hpp"
namespace vpbind {
inline void units_001(py::class_<PyAxisInfo>& cls_units_1) {
    cls_units_1.def(py::init([](py::object majloc, py::object minloc,
                         py::object majfmt, py::object minfmt,
                         py::object label, py::object deflim) {
                 return PyAxisInfo{std::move(majloc),
                                   std::move(minloc),
                                   std::move(majfmt),
                                   std::move(minfmt),
                                   std::move(label),
                                   std::move(deflim)};
             }),
             py::arg("majloc") = py::none(),
             py::arg("minloc") = py::none(),
             py::arg("majfmt") = py::none(),
             py::arg("minfmt") = py::none(),
             py::arg("label") = py::none(),
             py::arg("default_limits") = py::none());
    cls_units_1.def_readwrite("majloc", &PyAxisInfo::majloc);
    cls_units_1.def_readwrite("minloc", &PyAxisInfo::minloc);
    cls_units_1.def_readwrite("majfmt", &PyAxisInfo::majfmt);
    cls_units_1.def_readwrite("minfmt", &PyAxisInfo::minfmt);
    cls_units_1.def_readwrite("label", &PyAxisInfo::label);
    cls_units_1.def_readwrite("default_limits",
                       &PyAxisInfo::default_limits);
}

inline void units_002(py::class_<PyConversionInterface,
                   std::shared_ptr<PyConversionInterface>>& cif) {
    cif.def(py::init<>());
    cif.def_static("axisinfo",
                    [](py::object, py::object) {
                        return py::none();
                    },
                    py::arg("unit"), py::arg("axis"));
    cif.def_static("default_units",
                    [](py::object, py::object) {
                        return py::none();
                    },
                    py::arg("x"), py::arg("axis"));
    cif.def_static("convert",
                    [](py::object obj, py::object, py::object) {
                        return obj;
                    },
                    py::arg("obj"), py::arg("unit"),
                    py::arg("axis"));
}

inline void units_003(py::class_<PyDecimalConverter, PyConversionInterface,
                   std::shared_ptr<PyDecimalConverter>>& cls_units_2) {
    cls_units_2.def(py::init<>());
    cls_units_2.def_static("convert",
                    [](const py::object& v, py::object, py::object) {
                        return pyDecimalConvert(v);
                    },
                    py::arg("value"), py::arg("unit"),
                    py::arg("axis"));
}

inline void units_004(py::class_<PyUnitsRegistry, std::shared_ptr<PyUnitsRegistry>>& cls_units_3) {
    cls_units_3.def(py::init<>());
    cls_units_3.def("__getitem__",
             [](PyUnitsRegistry& r, const py::object& k) {
                 return py::reinterpret_borrow<py::object>(
                     r.d[k]);
             });
    cls_units_3.def("__setitem__",
             [](PyUnitsRegistry& r, const py::object& k,
                const py::object& v) { r.d[k] = v; });
    cls_units_3.def("__contains__",
             [](PyUnitsRegistry& r, const py::object& k) {
                 return r.d.contains(k);
             });
    cls_units_3.def("__len__", [](PyUnitsRegistry& r) { return r.d.size(); });
    cls_units_3.def("__iter__",
             [](PyUnitsRegistry& r) { return py::iter(r.d); },
             py::keep_alive<0, 1>());
    cls_units_3.def("get",
             [](PyUnitsRegistry& r, const py::object& k,
                const py::object& d) { return r.d.attr("get")(k, d); },
             py::arg("key"), py::arg("default") = py::none());
    cls_units_3.def("keys", [](PyUnitsRegistry& r) { return r.d.attr("keys")(); });
    cls_units_3.def("values",
             [](PyUnitsRegistry& r) { return r.d.attr("values")(); });
    cls_units_3.def("items",
             [](PyUnitsRegistry& r) { return r.d.attr("items")(); });
    cls_units_3.def("get_converter",
             [](PyUnitsRegistry&, const py::object& x) {
                 return unitsGetConverter(x);
             },
             py::arg("x"));
}

inline void units_005(py::class_<PyCategoryMap>& cls_units_4) {
    cls_units_4.def("__getitem__",
             [](PyCategoryMap& c, const py::object& k) {
                 std::string s;
                 if (py::isinstance<py::bytes>(k))
                     s = k.cast<std::string>();
                 else s = k.cast<std::string>();
                 int i = c.indexOf(s);
                 if (i < 0) throw py::key_error(s);
                 return i;
             });
    cls_units_4.def("__setitem__",
             [](PyCategoryMap& c, const py::object& k, int v) {
                 std::string s = k.cast<std::string>();
                 auto& l = c.list();
                 if (c.indexOf(s) >= 0) return;
                 if (v != int(l.size()))
                     throw py::value_error(
                         "categorical indices must be dense");
                 if (c.ax) {
                     if (c.isX) (void)c.ax->xCategoryIndex(s);
                     else (void)c.ax->yCategoryIndex(s);
                 } else l.push_back(s);
             });
    cls_units_4.def("__contains__",
             [](PyCategoryMap& c, const py::object& k) {
                 return c.indexOf(k.cast<std::string>()) >= 0;
             });
    cls_units_4.def("__len__",
             [](PyCategoryMap& c) { return c.list().size(); });
    cls_units_4.def("__iter__",
             [](PyCategoryMap& c) {
                 py::list keys;
                 for (auto& s : c.list()) keys.append(py::str(s));
                 return py::iter(keys);
             });
    cls_units_4.def("keys",
             [](PyCategoryMap& c) {
                 py::list keys;
                 for (auto& s : c.list()) keys.append(py::str(s));
                 return keys;
             });
    cls_units_4.def("values",
             [](PyCategoryMap& c) {
                 py::list vals;
                 for (size_t i = 0; i < c.list().size(); ++i)
                     vals.append(py::int_(i));
                 return vals;
             });
    cls_units_4.def("items",
             [](PyCategoryMap& c) {
                 py::list items;
                 size_t i = 0;
                 for (auto& s : c.list())
                     items.append(
                         py::make_tuple(py::str(s), py::int_(i++)));
                 return items;
             });
    cls_units_4.def("get",
             [](PyCategoryMap& c, const py::object& k,
                const py::object& d) -> py::object {
                 int i = c.indexOf(k.cast<std::string>());
                 return i >= 0 ? py::cast(i) : d;
             },
             py::arg("key"), py::arg("default") = py::none());
}

inline void units_006(py::class_<PyUnitData, std::shared_ptr<PyUnitData>>& cls_units_5) {
    cls_units_5.def(py::init([](py::object data) {
                 auto u = std::make_shared<PyUnitData>();
                 if (!data.is_none()) u->update(data);
                 return u;
             }),
             py::arg("data") = py::none());
    cls_units_5.def_property_readonly(
            "_mapping",
            [](PyUnitData& u) { return u.mapping(); });
    cls_units_5.def("update", &PyUnitData::update, py::arg("data"));
}

inline void units_007(auto&& catMapOf, py::class_<PyCategoryLocator, plot::Locator,
                   std::shared_ptr<PyCategoryLocator>>& cls_units_6, py::module_& m) {
    cls_units_6.def(py::init([catMapOf](const py::object& m) {
                 auto loc = std::make_shared<PyCategoryLocator>();
                 loc->map = catMapOf(m);
                 return loc;
             }),
             py::arg("units_mapping"));
    cls_units_6.def("__call__",
             [](PyCategoryLocator& l) {
                 return l.tickValues(-1e30f, 1e30f);
             });
    cls_units_6.def("tick_values",
             [](PyCategoryLocator& l, float lo, float hi) {
                 return l.tickValues(lo, hi);
             },
             py::arg("vmin"), py::arg("vmax"));
}

inline void units_008(auto&& catMapOf, py::class_<PyCategoryFormatter, plot::Formatter,
                   std::shared_ptr<PyCategoryFormatter>>& cls_units_7, py::module_& m) {
    cls_units_7.def(py::init([catMapOf](const py::object& m) {
                 auto fmt = std::make_shared<PyCategoryFormatter>();
                 fmt->map = catMapOf(m);
                 return fmt;
             }),
             py::arg("units_mapping"));
    cls_units_7.def("__call__",
             [](PyCategoryFormatter& f, float x, int pos) {
                 return f.format(x, pos);
             },
             py::arg("x"), py::arg("pos") = 0);
    cls_units_7.def("format_ticks",
             [](PyCategoryFormatter& f,
                const std::vector<float>& vals) {
                 std::vector<std::string> out;
                 out.reserve(vals.size());
                 for (float v : vals) out.push_back(f.format(v, 0));
                 return out;
             },
             py::arg("values"));
}

inline void units_009(py::class_<PyStrCategoryConverter, PyConversionInterface,
                   std::shared_ptr<PyStrCategoryConverter>>& cls_units_8) {
    cls_units_8.def(py::init<>());
    cls_units_8.def_static("convert",
                    [](const py::object& value,
                       const py::object& unit, py::object) {
                        return strCategoryConvert(value, unit);
                    },
                    py::arg("value"), py::arg("unit"),
                    py::arg("axis"));
    cls_units_8.def_static("axisinfo",
                    [](const py::object& unit, py::object) {
                        if (!py::isinstance<PyUnitData>(unit))
                            throw py::value_error(
                                "Provided unit is not valid for a "
                                "categorical converter, as it does "
                                "not have a _mapping attribute.");
                        auto& u = unit.cast<PyUnitData&>();
                        auto loc =
                            std::make_shared<PyCategoryLocator>();
                        loc->map = u.mapping();
                        auto fmt =
                            std::make_shared<PyCategoryFormatter>();
                        fmt->map = u.mapping();
                        return PyAxisInfo{py::cast(loc), py::none(),
                                          py::cast(fmt), py::none(),
                                          py::none(), py::none()};
                    },
                    py::arg("unit"), py::arg("axis"));
    cls_units_8.def_static("default_units",
                    [](const py::object& data,
                       const py::object& axisObj) -> py::object {
                        PyAxis& a = axisObj.cast<PyAxis&>();
                        py::object units =
                            axisUnits(a.ax, a.isX);
                        if (units.is_none()) {
                            auto u =
                                std::make_shared<PyUnitData>();
                            u->ax = a.ax;
                            u->isX = a.isX;
                            u->keepalive = a.owner;
                            u->update(data);
                            units = py::cast(u);
                            setAxisUnits(a.ax, a.isX, units);
                        } else {
                            units.attr("update")(data);
                        }
                        return units;
                    },
                    py::arg("data"), py::arg("axis"));
}

inline void units_010(auto&& cat, auto&& um) {
    // mpl: registry[str] = registry[np.str_] = registry[bytes] =
    // registry[np.bytes_] = StrCategoryConverter().
    {
        auto conv = cat.attr("StrCategoryConverter")();
        auto& reg = unitsReg().d;
        reg[py::str().get_type()] = conv;
        reg[py::bytes().get_type()] = conv;
        try {
            py::module_ np = py::module_::import("numpy");
            reg[np.attr("str_")] = conv;
            reg[np.attr("bytes_")] = conv;
        } catch (...) {
        }
        try {
            py::module_ dec = py::module_::import("decimal");
            reg[dec.attr("Decimal")] =
                um.attr("DecimalConverter")();
        } catch (...) {
        }
    }
}

inline void units_011(py::module_& m) {
    auto um = m.def_submodule("units");
    py::register_exception<PyConversionErrorExc>(
        um, "ConversionError", PyExc_TypeError);
    auto cls_units_1 = py::class_<PyAxisInfo>(um, "AxisInfo");
    // mpl units.AxisInfo — locator/formatter/label/limits bundle.
    units_001(cls_units_1);
    py::class_<PyConversionInterface,
               std::shared_ptr<PyConversionInterface>> cif(
        um, "ConversionInterface");
    units_002(cif);
    auto cls_units_2 = py::class_<PyDecimalConverter, PyConversionInterface,
               std::shared_ptr<PyDecimalConverter>>(
        um, "DecimalConverter");
    // mpl units.DecimalConverter.
    units_003(cls_units_2);
    auto cls_units_3 = py::class_<PyUnitsRegistry, std::shared_ptr<PyUnitsRegistry>>(
        um, "Registry");
    // mpl units.Registry — dict subclass with get_converter.
    units_004(cls_units_3);
    um.attr("registry") =
        py::cast(std::shared_ptr<PyUnitsRegistry>(
            &unitsReg(), [](PyUnitsRegistry*) {}));
    // mpl matplotlib.category.
    auto cat = m.def_submodule("category");
    auto cls_units_4 = py::class_<PyCategoryMap>(cat, "_CategoryMap");
    units_005(cls_units_4);
    auto cls_units_5 = py::class_<PyUnitData, std::shared_ptr<PyUnitData>>(
        cat, "UnitData");
    units_006(cls_units_5);
    // mpl StrCategoryLocator/StrCategoryFormatter take the shared
    // mapping dict (PyCategoryMap, UnitData, or plain dict).
    auto catMapOf = [](const py::object& m) -> PyCategoryMap {
        if (py::isinstance<PyCategoryMap>(m))
            return m.cast<PyCategoryMap>();
        if (py::isinstance<PyUnitData>(m))
            return m.cast<PyUnitData&>().mapping();
        if (py::isinstance<py::dict>(m)) {
            auto owned = std::make_shared<std::vector<std::string>>();
            for (auto [k, v] : m.cast<py::dict>()) {
                int idx = v.cast<int>();
                if (idx >= int(owned->size()))
                    owned->resize(size_t(idx) + 1);
                (*owned)[size_t(idx)] = k.cast<std::string>();
            }
            return PyCategoryMap{nullptr, true, nullptr, owned};
        }
        throw py::type_error(
            "expected a units mapping, UnitData, or dict");
    };
    auto cls_units_6 = py::class_<PyCategoryLocator, plot::Locator,
               std::shared_ptr<PyCategoryLocator>>(
        cat, "StrCategoryLocator");
    units_007(catMapOf, cls_units_6, m);
    auto cls_units_7 = py::class_<PyCategoryFormatter, plot::Formatter,
               std::shared_ptr<PyCategoryFormatter>>(
        cat, "StrCategoryFormatter");
    units_008(catMapOf, cls_units_7, m);
    auto cls_units_8 = py::class_<PyStrCategoryConverter, PyConversionInterface,
               std::shared_ptr<PyStrCategoryConverter>>(
        cat, "StrCategoryConverter");
    units_009(cls_units_8);
    units_010(cat, um);
}

} // namespace vpbind
