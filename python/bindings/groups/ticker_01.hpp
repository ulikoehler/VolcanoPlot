// ticker bindings — generated part 01
#pragma once
#include "../common.hpp"
namespace vpbind {
inline void ticker_001(py::class_<plot::Locator, std::shared_ptr<plot::Locator>>& cls_ticker_1, auto&& tsFor) {
    cls_ticker_1.def("tick_values",
             [](const plot::Locator& l, const py::object& vmin,
                const py::object& vmax) {
                 auto toNum = [](const py::object& o) -> double {
                     if (py::isinstance<py::float_>(o) ||
                         py::isinstance<py::int_>(o))
                         return o.cast<double>();
                     return py::module_::import("volcanoplot")
                         .attr("dates").attr("date2num")(o)
                         .cast<double>();
                 };
                 return l.tickValuesD(toNum(vmin), toNum(vmax));
             },
             py::arg("vmin"), py::arg("vmax"));
    cls_ticker_1.def("__call__",
             [tsFor](const plot::Locator& l) {
                 auto& ts = tsFor(&l);
                 return l.tickValuesD(ts.vmin, ts.vmax);
             });
    cls_ticker_1.def_property("axis",
             [tsFor](const plot::Locator& l) -> py::object {
                 auto& a = tsFor(&l).axis;
                 return a.ptr() ? a : py::none();
             },
             [tsFor](plot::Locator& l, const py::object& a) {
                 tsFor(&l).axis = a;
             });
    cls_ticker_1.def("set_axis",
             [tsFor](plot::Locator& l, const py::object& a) {
                 tsFor(&l).axis = a;
             }, py::arg("axis"));
    cls_ticker_1.def("set_view_interval",
             [tsFor](plot::Locator& l, double vmin, double vmax) {
                 tsFor(&l).vmin = vmin;
                 tsFor(&l).vmax = vmax;
             }, py::arg("vmin"), py::arg("vmax"));
    cls_ticker_1.def("set_data_interval",
             [tsFor](plot::Locator& l, double vmin, double vmax) {
                 tsFor(&l).dvmin = vmin;
                 tsFor(&l).dvmax = vmax;
             }, py::arg("vmin"), py::arg("vmax"));
    cls_ticker_1.def("view_limits",
             [tsFor](const plot::Locator& l, double vmin, double vmax) {
                 auto& ts = tsFor(&l);
                 // mpl Locator.view_limits(vmin, vmax) — union with the
                 // stored interval, clamped to finite bounds.
                 if (!std::isfinite(vmin) && !std::isfinite(vmax))
                     return std::pair{ts.vmin, ts.vmax};
                 return std::pair{std::min(ts.vmin, vmin),
                                  std::max(ts.vmax, vmax)};
             },
             py::arg("vmin") = -std::numeric_limits<double>::infinity(),
             py::arg("vmax") = std::numeric_limits<double>::infinity());
    cls_ticker_1.def("pan",
             [tsFor](plot::Locator& l, int numsteps) {
                 auto& ts = tsFor(&l);
                 // mpl: step the view interval by numsteps ticks of the
                 // current stride.
                 auto ticks = l.tickValuesD(ts.vmin, ts.vmax);
                 if (ticks.size() < 2) return;
                 double stride = ticks[1] - ticks[0];
                 ts.vmin += numsteps * stride;
                 ts.vmax += numsteps * stride;
             }, py::arg("numsteps"));
    cls_ticker_1.def("zoom",
             [tsFor](plot::Locator& l, const std::string& direction) {
                 auto& ts = tsFor(&l);
                 // mpl: step the view interval by the tick stride
                 // ("in" zooms toward the data center).
                 auto ticks = l.tickValuesD(ts.vmin, ts.vmax);
                 if (ticks.size() < 2) return;
                 double stride = ticks[1] - ticks[0];
                 if (direction == "in") {
                     ts.vmin += stride;
                     ts.vmax -= stride;
                 } else if (direction == "out") {
                     ts.vmin -= stride;
                     ts.vmax += stride;
                 } else
                     throw std::invalid_argument(
                         "direction must be 'in' or 'out'");
             }, py::arg("direction"));
    cls_ticker_1.def("refresh",
             [tsFor](plot::Locator& l) {
                 // mpl: re-read the axis interval; a no-op without one.
             });
    cls_ticker_1.def("raise_if_exceeds",
             [](const plot::Locator&, const std::vector<double>& locs) {
                 if (locs.size() > 1000)  // mpl ticker.MAXTICKS
                     throw std::runtime_error(
                         std::format(
                             "Locator attempting to generate {} ticks "
                             "([{}, ..., {}]), which exceeds "
                             "Locator.MAXTICKS (1000).",
                             locs.size(), locs.front(), locs.back()));
                 return locs;
             }, py::arg("locs"));
    cls_ticker_1.def("set_params",
             [](plot::Locator&, const py::kwargs&) {
                 // base mpl Locator.set_params() is a no-op.
             });
    cls_ticker_1.def_static("nonsingular",
             [](double v0, double v1) {
                 // mpl ticker.nonsingular: expand zero-width views.
                 if (v0 == v1) {
                     v0 -= 0.001 * std::abs(v0);
                     v1 += 0.001 * std::abs(v1);
                     if (v0 == v1) { v0 = -1.0; v1 = 1.0; }
                 }
                 if (v0 > v1) std::swap(v0, v1);
                 return std::pair{v0, v1};
             },
             py::arg("vmin"), py::arg("vmax"));
}

inline void ticker_002(py::class_<plot::Formatter, std::shared_ptr<plot::Formatter>>& cls_ticker_2, auto&& tsFor) {
    cls_ticker_2.def("__call__",
             [](const plot::Formatter& f, double x,
                const py::object& pos) {
                 std::string s = f.format(float(x), pos.is_none()
                     ? 0 : pos.cast<int>());
                 // mpl __call__ wraps in fix_minus (unicode minus).
                 if (f.unicodeMinus()) {
                     std::string out;
                     for (size_t i = 0; i < s.size(); ++i)
                         if (s[i] == '-') out += "\xe2\x88\x92";
                         else out += s[i];
                     return out;
                 }
                 return s;
             }, py::arg("x"), py::arg("pos") = py::none());
    cls_ticker_2.def("format_ticks",
             [](plot::Formatter& f,
                const std::vector<float>& values) {
                 f.setLocs(std::span(values));
                 py::list out;
                 for (size_t i = 0; i < values.size(); ++i)
                     out.append(f.format(values[i], int(i)));
                 return out;
             }, py::arg("values"));
    cls_ticker_2.def("format_data",
             [](const plot::Formatter& f, double value) {
                 return f.format(float(value), 0);
             }, py::arg("value"));
    cls_ticker_2.def("format_data_short",
             [](const plot::Formatter&, double value) {
                 return py::str(py::float_(value));
             }, py::arg("value"));
    cls_ticker_2.def("get_offset",
             [](const plot::Formatter& f) { return f.offsetText(); });
    cls_ticker_2.def_property("axis",
             [tsFor](const plot::Formatter& f) -> py::object {
                 auto& a = tsFor(&f).axis;
                 return a.ptr() ? a : py::none();
             },
             [tsFor](plot::Formatter& f, const py::object& a) {
                 tsFor(&f).axis = a;
             });
    cls_ticker_2.def("set_axis",
             [tsFor](plot::Formatter& f, const py::object& a) {
                 tsFor(&f).axis = a;
             }, py::arg("axis"));
    cls_ticker_2.def("set_view_interval",
             [tsFor](plot::Formatter& f, double vmin, double vmax) {
                 tsFor(&f).vmin = vmin;
                 tsFor(&f).vmax = vmax;
                 f.setViewInterval(float(vmin), float(vmax));
             }, py::arg("vmin"), py::arg("vmax"));
    cls_ticker_2.def("set_data_interval",
             [tsFor](plot::Formatter& f, double vmin, double vmax) {
                 tsFor(&f).dvmin = vmin;
                 tsFor(&f).dvmax = vmax;
             }, py::arg("vmin"), py::arg("vmax"));
    cls_ticker_2.def("set_locs",
             [](plot::Formatter& f, const std::vector<float>& locs) {
                 f.setLocs(std::span(locs));
             }, py::arg("locs"));
    cls_ticker_2.def("set_params",
             [](plot::Formatter&, const py::kwargs&) {});
    cls_ticker_2.def_static("fix_minus",
             [](const std::string& s) {
                 // mpl Formatter.fix_minus: '-' → U+2212 (unicode_minus
                 // rcParam is always on here).
                 std::string out;
                 for (char c : s)
                     if (c == '-') out += "\xe2\x88\x92";
                     else out += c;
                 return out;
             }, py::arg("s"));
}

inline void ticker_003(py::class_<plot::NullLocator, plot::Locator,
               std::shared_ptr<plot::NullLocator>>& cls_ticker_3) {
    cls_ticker_3.def(py::init<>());
}

inline void ticker_004(py::class_<plot::FixedLocator, plot::Locator,
               std::shared_ptr<plot::FixedLocator>>& cls_ticker_4) {
    cls_ticker_4.def(py::init([](const py::object& ticks) {
                 return std::make_shared<plot::FixedLocator>(
                     toFloats(ticks));
             }),
             py::arg("ticks"));
}

inline void ticker_005(py::class_<plot::LinearLocator, plot::Locator,
               std::shared_ptr<plot::LinearLocator>>& cls_ticker_5) {
    cls_ticker_5.def(py::init<int>(), py::arg("numticks") = 0);
}

inline void ticker_006(py::class_<plot::MultipleLocator, plot::Locator,
               std::shared_ptr<plot::MultipleLocator>>& cls_ticker_6) {
    cls_ticker_6.def(py::init<float, float>(), py::arg("base"),
             py::arg("offset") = 0.0f);
}

inline void ticker_007(py::class_<plot::IndexLocator, plot::Locator,
               std::shared_ptr<plot::IndexLocator>>& cls_ticker_7) {
    cls_ticker_7.def(py::init<float, float>(), py::arg("base"),
             py::arg("offset") = 0.0f);
}

inline void ticker_008(py::class_<plot::MaxNLocator, plot::Locator,
               std::shared_ptr<plot::MaxNLocator>>& cls_ticker_8) {
    cls_ticker_8.def(py::init<int>(), py::arg("nbins") = 10);
}

inline void ticker_009(py::class_<plot::AutoLocator, plot::MaxNLocator,
               std::shared_ptr<plot::AutoLocator>>& cls_ticker_9) {
    cls_ticker_9.def(py::init<>());
}

inline void ticker_010(py::class_<plot::LogLocator, plot::Locator,
               std::shared_ptr<plot::LogLocator>>& cls_ticker_10) {
    cls_ticker_10.def(py::init<float, int>(), py::arg("base") = 10.0f,
             py::arg("numticks") = 9);
}

inline void ticker_011(py::class_<plot::SymmetricalLogLocator, plot::Locator,
               std::shared_ptr<plot::SymmetricalLogLocator>>& cls_ticker_11) {
    cls_ticker_11.def(py::init<float>(), py::arg("linthresh") = 2.0f);
}

inline void ticker_012(py::class_<plot::LogitLocator, plot::Locator,
               std::shared_ptr<plot::LogitLocator>>& cls_ticker_12) {
    cls_ticker_12.def(py::init<>());
}

inline void ticker_013(py::class_<plot::AutoMinorLocator, plot::Locator,
               std::shared_ptr<plot::AutoMinorLocator>>& cls_ticker_13) {
    cls_ticker_13.def(py::init<int>(), py::arg("ndivs") = 0);
}

inline void ticker_014(py::class_<plot::NullFormatter, plot::Formatter,
               std::shared_ptr<plot::NullFormatter>>& cls_ticker_14) {
    cls_ticker_14.def(py::init<>());
}

inline void ticker_015(py::class_<plot::FixedFormatter, plot::Formatter,
               std::shared_ptr<plot::FixedFormatter>>& cls_ticker_15) {
    cls_ticker_15.def(py::init<std::vector<std::string>>(), py::arg("labels"));
}

inline void ticker_016(py::class_<plot::FuncFormatter, plot::Formatter,
               std::shared_ptr<plot::FuncFormatter>>& cls_ticker_16) {
    cls_ticker_16.def(py::init([](py::function f) {
                 return std::make_shared<plot::FuncFormatter>(
                     [f](float v, int pos) {
                         py::gil_scoped_acquire gil;
                         return f(v, pos).cast<std::string>();
                     });
             }),
             py::arg("func"), "mpl FuncFormatter — func(value, pos).");
}

inline void ticker_017(py::class_<plot::FormatStrFormatter, plot::Formatter,
               std::shared_ptr<plot::FormatStrFormatter>>& cls_ticker_17) {
    cls_ticker_17.def(py::init<std::string>(), py::arg("fmt"),
             "mpl printf-style format, e.g. '%.2f'.");
}

inline void ticker_018(py::class_<plot::StrMethodFormatter, plot::Formatter,
               std::shared_ptr<plot::StrMethodFormatter>>& cls_ticker_18) {
    cls_ticker_18.def(py::init<std::string>(), py::arg("fmt"),
             "mpl '{x}' / '{pos}' template.");
}

inline void ticker_019(py::class_<plot::ScalarFormatter, plot::Formatter,
               std::shared_ptr<plot::ScalarFormatter>>& cls_ticker_19) {
    cls_ticker_19.def(py::init<>());
    cls_ticker_19.def_readwrite("scilimits", &plot::ScalarFormatter::scilimits);
    cls_ticker_19.def_readwrite("useOffset", &plot::ScalarFormatter::useOffset);
    cls_ticker_19.def_readwrite("useMathText",
                       &plot::ScalarFormatter::useMathText);
}

inline void ticker_020(py::class_<plot::LogFormatter, plot::Formatter,
               std::shared_ptr<plot::LogFormatter>>& cls_ticker_20) {
    cls_ticker_20.def(py::init<float>(), py::arg("base") = 10.0f);
    cls_ticker_20.def_readwrite("labelOnlyBase",
                       &plot::LogFormatter::labelOnlyBase);
    cls_ticker_20.def_readwrite("minorThresholds",
                       &plot::LogFormatter::minorThresholds);
}

inline void ticker_021(py::class_<plot::LogFormatterExponent, plot::LogFormatter,
               std::shared_ptr<plot::LogFormatterExponent>>& cls_ticker_21) {
    cls_ticker_21.def(py::init<float>(), py::arg("base") = 10.0f);
}

inline void ticker_022(py::class_<plot::LogFormatterMathtext, plot::LogFormatter,
               std::shared_ptr<plot::LogFormatterMathtext>>& cls_ticker_22) {
    cls_ticker_22.def(py::init<float>(), py::arg("base") = 10.0f);
}

inline void ticker_023(py::class_<plot::LogFormatterSciNotation, plot::LogFormatter,
               std::shared_ptr<plot::LogFormatterSciNotation>>& cls_ticker_23) {
    cls_ticker_23.def(py::init<float>(), py::arg("base") = 10.0f);
}

inline void ticker_024(py::class_<plot::LogitFormatter, plot::Formatter,
               std::shared_ptr<plot::LogitFormatter>>& cls_ticker_24) {
    cls_ticker_24.def(py::init<>());
}

inline void ticker_025(py::class_<plot::EngFormatter, plot::Formatter,
               std::shared_ptr<plot::EngFormatter>>& cls_ticker_25) {
    cls_ticker_25.def(py::init<std::string, int, std::string>(),
             py::arg("unit") = "", py::arg("places") = -1,
             py::arg("sep") = " ");
}

inline void ticker_026(py::class_<plot::PercentFormatter, plot::Formatter,
               std::shared_ptr<plot::PercentFormatter>>& cls_ticker_26) {
    cls_ticker_26.def(py::init<float, int, std::string>(),
             py::arg("xmax") = 100.0f, py::arg("decimals") = -1,
             py::arg("symbol") = "%");
}

inline void ticker_027(py::class_<plot::AsinhLocator, plot::Locator,
               std::shared_ptr<plot::AsinhLocator>>& cls_ticker_27) {
    cls_ticker_27.def(py::init<double, int, double, double,
                      std::vector<double>>(),
             py::arg("linear_width"), py::arg("numticks") = 11,
             py::arg("symthresh") = 0.2, py::arg("base") = 10.0,
             py::arg("subs") = std::vector<double>{});
}

inline void ticker_028(py::module_& m) {
    // ── mpl matplotlib.ticker submodule ─────────────────────────
    // The locator/formatter classes are bound on the top module for
    // convenience; matplotlib exposes them under matplotlib.ticker.
    {
        auto tk = m.def_submodule("ticker");
        for (const char* n : {
                 "Locator", "Formatter", "NullLocator", "FixedLocator",
                 "LinearLocator", "MultipleLocator", "IndexLocator",
                 "MaxNLocator", "AutoLocator", "LogLocator",
                 "SymmetricalLogLocator", "LogitLocator",
                 "AsinhLocator", "AutoMinorLocator", "NullFormatter",
                 "FixedFormatter", "FuncFormatter",
                 "FormatStrFormatter", "StrMethodFormatter",
                 "ScalarFormatter", "LogFormatter",
                 "LogFormatterExponent", "LogFormatterMathtext",
                 "LogFormatterSciNotation", "LogitFormatter",
                 "EngFormatter", "PercentFormatter"})
            if (py::hasattr(m, n)) tk.attr(n) = m.attr(n);
    }
}

} // namespace vpbind
