// dates bindings — generated part 01
#pragma once
#include "../common.hpp"
namespace vpbind {
inline void dates_001(auto&& dm) {
    dm.def("date2num",
        [](const py::object& d) -> py::object {
            auto mod = py::module_::import("datetime");
            auto one = [&](const py::object& o) -> double {
                if (py::isinstance<py::float_>(o) ||
                    py::isinstance<py::int_>(o))
                    return o.cast<double>();
                py::object o2 = o;
                if (!py::isinstance(o2, mod.attr("datetime")) &&
                    py::isinstance(o2, mod.attr("date")))
                    o2 = mod.attr("datetime").attr("combine")(
                        o, mod.attr("time")());
                if (!py::isinstance(o2, mod.attr("datetime")))
                    throw std::invalid_argument(
                        "date2num: expected datetime/date/float");
                // mpl _dt64_to_ordinalf: aware → UTC-naive, then
                // (int64 epoch seconds + frac/1e9) / 86400.
                if (!o2.attr("tzinfo").is_none())
                    o2 = o2.attr("astimezone")(
                             mod.attr("timezone").attr("utc"))
                             .attr("replace")(
                                 py::arg("tzinfo") = py::none());
                py::object epoch = mod.attr("datetime")(
                    1970, 1, 1);
                py::object td = o2.attr("__sub__")(epoch);
                const double S =
                    td.attr("days").cast<int64_t>() * 86400.0 +
                    td.attr("seconds").cast<double>();
                return (S + td.attr("microseconds").cast<double>() /
                                1e6) / 86400.0;
            };
            if (py::isinstance<py::sequence>(d) &&
                !py::isinstance<py::str>(d)) {
                py::list out;
                for (auto item : d)
                    out.append(one(item.cast<py::object>()));
                return out;
            }
            return py::float_(one(d));
        },
        py::arg("d"));
}

inline void dates_002(auto&& dm) {
    dm.def("num2date",
        [](const py::object& v) -> py::object {
            auto mod = py::module_::import("datetime");
            auto one = [&](double days) -> py::object {
                return mod.attr("datetime").attr("fromtimestamp")(
                    days * 86400.0,
                    py::arg("tz") = mod.attr("timezone").attr("utc"));
            };
            if (py::isinstance<py::sequence>(v) &&
                !py::isinstance<py::str>(v)) {
                py::list out;
                for (auto item : v)
                    out.append(one(item.cast<double>()));
                return out;
            }
            return one(v.cast<double>());
        },
        py::arg("v"));
}

inline void dates_003(auto&& dm) {
    dm.def("strfnum", [](double days, const std::string& fmt) {
        return pd::strfnum(float(days), fmt.c_str());
    }, py::arg("days"), py::arg("fmt"));
}

inline void dates_004(py::class_<pd::YearLocator, plot::Locator,
                   std::shared_ptr<pd::YearLocator>>& cls_dates_1) {
    cls_dates_1.def(py::init([](int base, int month, int day,
                         const py::object& tz) {
                 (void)tz;
                 return pd::YearLocator{base, month, day};
             }),
             py::arg("base") = 1, py::arg("month") = 1,
             py::arg("day") = 1, py::arg("tz") = py::none());
}

inline void dates_005(py::class_<pd::MonthLocator, plot::Locator,
                   std::shared_ptr<pd::MonthLocator>>& cls_dates_2, auto&& intSet) {
    cls_dates_2.def(py::init([intSet](const py::object& bymonth, int day,
                               int interval,
                               const py::object& tz) {
                 (void)tz;
                 pd::MonthLocator l{interval, day};
                 l.bymonth = intSet(bymonth);
                 return l;
             }),
             py::arg("bymonth") = py::none(),
             py::arg("bymonthday") = 1, py::arg("interval") = 1,
             py::arg("tz") = py::none());
}

inline void dates_006(py::class_<pd::WeekdayLocator, plot::Locator,
                   std::shared_ptr<pd::WeekdayLocator>>& cls_dates_3) {
    cls_dates_3.def(py::init([](const py::object& byweekday, int interval,
                         const py::object& tz) {
                 (void)tz;
                 int wd = 0;
                 if (py::isinstance<py::int_>(byweekday))
                     wd = byweekday.cast<int>();
                 else if (py::isinstance<PyWeekday>(byweekday))
                     wd = byweekday.cast<PyWeekday>().weekday;
                 else if (!byweekday.is_none())
                     wd = byweekday.attr("weekday").cast<int>();
                 return pd::WeekdayLocator{interval, wd};
             }),
             py::arg("byweekday") = 0, py::arg("interval") = 1,
             py::arg("tz") = py::none());
}

inline void dates_007(py::class_<pd::DayLocator, plot::Locator,
                   std::shared_ptr<pd::DayLocator>>& cls_dates_4, auto&& intSet) {
    cls_dates_4.def(py::init([intSet](const py::object& bymonthday,
                               int interval, const py::object& tz) {
                 (void)tz;
                 pd::DayLocator l{interval};
                 l.bymonthday = intSet(bymonthday);
                 return l;
             }),
             py::arg("bymonthday") = py::none(),
             py::arg("interval") = 1, py::arg("tz") = py::none());
}

inline void dates_008(py::class_<pd::HourLocator, plot::Locator,
                   std::shared_ptr<pd::HourLocator>>& cls_dates_5, auto&& intSet) {
    cls_dates_5.def(py::init([intSet](const py::object& byhour,
                               int interval, const py::object& tz) {
                 (void)tz;
                 pd::HourLocator l{interval};
                 l.byhour = intSet(byhour);
                 return l;
             }),
             py::arg("byhour") = py::none(),
             py::arg("interval") = 1, py::arg("tz") = py::none());
}

inline void dates_009(py::class_<pd::MinuteLocator, plot::Locator,
                   std::shared_ptr<pd::MinuteLocator>>& cls_dates_6, auto&& intSet) {
    cls_dates_6.def(py::init([intSet](const py::object& byminute,
                               int interval, const py::object& tz) {
                 (void)tz;
                 pd::MinuteLocator l{interval};
                 l.byminute = intSet(byminute);
                 return l;
             }),
             py::arg("byminute") = py::none(),
             py::arg("interval") = 1, py::arg("tz") = py::none());
}

inline void dates_010(py::class_<pd::SecondLocator, plot::Locator,
                   std::shared_ptr<pd::SecondLocator>>& cls_dates_7, auto&& intSet) {
    cls_dates_7.def(py::init([intSet](const py::object& bysecond,
                               int interval, const py::object& tz) {
                 (void)tz;
                 pd::SecondLocator l{interval};
                 l.bysecond = intSet(bysecond);
                 return l;
             }),
             py::arg("bysecond") = py::none(),
             py::arg("interval") = 1, py::arg("tz") = py::none());
}

inline void dates_011(py::class_<pd::MicrosecondLocator, plot::Locator,
                   std::shared_ptr<pd::MicrosecondLocator>>& cls_dates_8) {
    cls_dates_8.def(py::init([](int64_t interval, const py::object& tz) {
                 (void)tz;
                 return pd::MicrosecondLocator(interval);
             }),
             py::arg("interval") = 1, py::arg("tz") = py::none());
}

inline void dates_012(py::class_<pd::AutoDateLocator, plot::Locator,
                   std::shared_ptr<pd::AutoDateLocator>>& cls_dates_9) {
    cls_dates_9.def(py::init([](const py::object& tz, int minticks,
                         const py::object& maxticks,
                         bool intervalMultiples) {
                 (void)tz;  // UTC only
                 pd::AutoDateLocator l;
                 l.minticks = minticks;
                 if (py::isinstance<py::dict>(maxticks)) {
                     for (auto kv : maxticks.cast<py::dict>())
                         l.maxticks[kv.first.cast<int>()] =
                             kv.second.cast<int>();
                 } else if (!maxticks.is_none()) {
                     const int mt = maxticks.cast<int>();
                     for (int f : {0, 1, 3, 4, 5, 6, 7})
                         l.maxticks[f] = mt;
                 }
                 l.intervalMultiples = intervalMultiples;
                 return l;
             }),
             py::arg("tz") = py::none(), py::arg("minticks") = 5,
             py::arg("maxticks") = py::none(),
             py::arg("interval_multiples") = true);
    cls_dates_9.def_readwrite("minticks", &pd::AutoDateLocator::minticks);
    cls_dates_9.def_readwrite("maxticks", &pd::AutoDateLocator::maxticks);
    cls_dates_9.def_readwrite("interval_multiples",
                       &pd::AutoDateLocator::intervalMultiples);
}

inline void dates_013(py::class_<PyRRuleLocator, plot::Locator,
                   std::shared_ptr<PyRRuleLocator>>& cls_dates_10) {
    cls_dates_10.def(py::init([](const py::object& o, const py::object& tz) {
                 (void)tz;
                 return std::make_shared<PyRRuleLocator>(o);
             }),
             py::arg("o"), py::arg("tz") = py::none());
    cls_dates_10.def_readonly("rule", &PyRRuleLocator::rule);
}

inline void dates_014(py::class_<pd::DateFormatter, plot::Formatter,
                   std::shared_ptr<pd::DateFormatter>>& cls_dates_11) {
    cls_dates_11.def(py::init<std::string>(), py::arg("fmt"));
}

inline void dates_015(py::class_<pd::AutoDateFormatter, plot::Formatter,
                   std::shared_ptr<pd::AutoDateFormatter>>& cls_dates_12) {
    cls_dates_12.def(py::init<>());
}

inline void dates_016(py::class_<pd::ConciseDateFormatter, plot::Formatter,
                   std::shared_ptr<pd::ConciseDateFormatter>>& cls_dates_13) {
    cls_dates_13.def(py::init([](py::object locator, py::object tz,
                         py::object formats, py::object offFmts,
                         py::object zeroFmts, bool showOff) {
                 auto fill = [](const py::object& seq,
                                std::array<const char*, 6>& out,
                                auto holder) {
                     if (seq.is_none()) return;
                     auto v = seq.cast<std::vector<std::string>>();
                     for (size_t i = 0; i < v.size() && i < 6; ++i)
                         out[i] = holder(std::move(v[i]));
                 };
                 auto strings = std::make_shared<
                     std::deque<std::string>>();
                 auto holder = [strings](std::string s) {
                     strings->push_back(std::move(s));
                     return strings->back().c_str();
                 };
                 std::array<const char*, 6> fmt =
                     {"%Y", "%b", "%d", "%H:%M", "%H:%M", "%S.%f"};
                 std::array<const char*, 6> off =
                     {"", "%Y", "%Y-%b", "%Y-%b-%d",
                      "%Y-%b-%d %H:%M", "%Y-%b-%d %H:%M"};
                 std::array<const char*, 6> zro =
                     {"", "%Y", "%b", "%b-%d", "%H:%M", "%H:%M"};
                 fill(formats, fmt, holder);
                 fill(offFmts, off, holder);
                 fill(zeroFmts, zro, holder);
                 auto p = std::shared_ptr<pd::ConciseDateFormatter>(
                     new pd::ConciseDateFormatter(fmt, off, zro,
                                                  showOff),
                     [strings](pd::ConciseDateFormatter* q) {
                         delete q;
                     });
                 return p;
             }),
             py::arg("locator") = py::none(),
             py::arg("tz") = py::none(),
             py::arg("formats") = py::none(),
             py::arg("offset_formats") = py::none(),
             py::arg("zero_formats") = py::none(),
             py::arg("show_offset") = true);
}

inline void dates_017(py::class_<pd::DateConverter,
                   std::shared_ptr<pd::DateConverter>>& cls_dates_14) {
    cls_dates_14.def(py::init<>());
        // mpl ConversionInterface statics: convert/axisinfo/
        // default_units. axisinfo mirrors mpl dates.py: majloc =
        // AutoDateLocator, majfmt = AutoDateFormatter, no label or
        // default limits.
    cls_dates_14.def_static("convert",
                    [](const py::object& v, const py::object&,
                       const py::object&) {
                        return pyDateConvert(v);
                    },
                    py::arg("value"), py::arg("unit"),
                    py::arg("axis"));
    cls_dates_14.def_static("axisinfo",
                    [](const py::object&, const py::object&) {
                        PyAxisInfo info;
                        info.majloc = py::cast(
                            std::shared_ptr<plot::Locator>(
                                std::make_shared<pd::AutoDateLocator>()));
                        info.majfmt = py::cast(
                            std::shared_ptr<plot::Formatter>(
                                std::make_shared<pd::AutoDateFormatter>()));
                        info.label = py::str("");
                        return py::cast(info);
                    },
                    py::arg("unit"), py::arg("axis"));
    cls_dates_14.def_static("default_units",
                    [](const py::object&, const py::object&) {
                        return py::none();
                    },
                    py::arg("x"), py::arg("axis"));
}

inline void dates_018(py::class_<pd::ConciseDateConverter, pd::DateConverter,
                   std::shared_ptr<pd::ConciseDateConverter>>& cls_dates_15) {
    cls_dates_15.def(py::init<>());
}

inline void dates_019(auto&& dm) {
    // mpl: importing matplotlib.dates registers DateConverter for
    // the datetime types in units.registry — so plotting datetime
    // objects "just works" through the units machinery.
    {
        py::object conv = dm.attr("DateConverter")();
        auto& reg = unitsReg().d;
        try {
            py::module_ dtmod = py::module_::import("datetime");
            reg[dtmod.attr("datetime")] = conv;
            reg[dtmod.attr("date")] = conv;
            reg[dtmod.attr("time")] = conv;
        } catch (...) {
        }
        try {
            py::module_ np = py::module_::import("numpy");
            reg[np.attr("datetime64")] = conv;
        } catch (...) {
        }
    }
}

inline void dates_020(py::class_<PyWeekday>& cls_dates_16) {
    cls_dates_16.def(py::init<int>(), py::arg("weekday"));
    cls_dates_16.def_readwrite("weekday", &PyWeekday::weekday);
    cls_dates_16.def_readwrite("n", &PyWeekday::n);
    cls_dates_16.def("__call__",
             [](const PyWeekday& w, int n) {
                 return PyWeekday{w.weekday, n};
             },
             py::arg("n"));
    cls_dates_16.def("__int__", [](const PyWeekday& w) { return w.weekday; });
    cls_dates_16.def("__index__",
             [](const PyWeekday& w) { return w.weekday; });
    cls_dates_16.def("__eq__",
             [](const PyWeekday& w, const py::object& o) {
                 if (py::isinstance<py::int_>(o))
                     return w.weekday == o.cast<int>();
                 if (py::isinstance<PyWeekday>(o)) {
                     auto v = o.cast<PyWeekday>();
                     return w.weekday == v.weekday && w.n == v.n;
                 }
                 return false;
             },
             py::arg("other"));
    cls_dates_16.def("__hash__",
             [](const PyWeekday& w) { return w.weekday; });
    cls_dates_16.def("__repr__", [](const PyWeekday& w) {
            static const char* names[] = {"MO", "TU", "WE", "TH",
                                          "FR", "SA", "SU"};
            std::string s = names[w.weekday % 7];
            if (w.n) s += std::format("(+{})", w.n);
            return s;
        });
}

inline void dates_021(auto&& dm) {
    {
        auto mod = py::module_::import("datetime");
        dm.attr("UTC") = mod.attr("timezone").attr("utc");
    }
}

} // namespace vpbind
