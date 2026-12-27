// dates bindings — generated part 02
#pragma once
#include "../common.hpp"
namespace vpbind {
inline void dates_022(auto&& dm) {
    dm.def("drange",
        [](const py::object& dstart, const py::object& dend,
           const py::object& delta) {
            auto dm2 =
                py::module_::import("volcanoplot").attr("dates");
            const double start =
                dm2.attr("date2num")(dstart).cast<double>();
            const double stop =
                dm2.attr("date2num")(dend).cast<double>();
            const double step =
                delta.attr("total_seconds")().cast<double>() /
                86400.0;
            const int n =
                int(std::ceil((stop - start) / step));
            py::list out;
            for (int i = 0; i < n; ++i)
                out.append(start + step * i);
            return out;
        },
        py::arg("dstart"), py::arg("dend"), py::arg("delta"));
}

inline void dates_023(auto&& dm) {
    dm.def("datestr2num",
        [](const py::object& d) -> py::object {
            auto mod = py::module_::import("datetime");
            auto dm2 =
                py::module_::import("volcanoplot").attr("dates");
            auto one = [&](const py::object& s) -> py::object {
                py::object dt;
                try {
                    dt = mod.attr("datetime").attr("fromisoformat")(
                        s);
                } catch (const py::error_already_set&) {
                    auto parser =
                        py::module_::import("dateutil.parser");
                    dt = parser.attr("parse")(s);
                }
                return dm2.attr("date2num")(dt);
            };
            if (py::isinstance<py::sequence>(d) &&
                !py::isinstance<py::str>(d)) {
                py::list out;
                for (auto item : d)
                    out.append(one(item.cast<py::object>()));
                return out;
            }
            return one(d);
        },
        py::arg("d"));
}

inline void dates_024(py::module_& m) {
    auto dm = m.def_submodule("dates");
    dates_001(dm);
    dates_002(dm);
    dates_003(dm);
    // mpl accepts ints or (lists of) ints for the byxxx kwargs.
    auto intSet = [](const py::object& o) {
        std::vector<int> out;
        if (o.is_none()) return out;
        if (py::isinstance<py::sequence>(o) &&
            !py::isinstance<py::str>(o))
            for (auto v : o) out.push_back(v.cast<int>());
        else out.push_back(o.cast<int>());
        return out;
    };
    auto cls_dates_1 = py::class_<pd::YearLocator, plot::Locator,
               std::shared_ptr<pd::YearLocator>>(dm, "YearLocator");
    dates_004(cls_dates_1);
    auto cls_dates_2 = py::class_<pd::MonthLocator, plot::Locator,
               std::shared_ptr<pd::MonthLocator>>(dm, "MonthLocator");
    dates_005(cls_dates_2, intSet);
    auto cls_dates_3 = py::class_<pd::WeekdayLocator, plot::Locator,
               std::shared_ptr<pd::WeekdayLocator>>(dm,
                                                    "WeekdayLocator");
    dates_006(cls_dates_3);
    auto cls_dates_4 = py::class_<pd::DayLocator, plot::Locator,
               std::shared_ptr<pd::DayLocator>>(dm, "DayLocator");
    dates_007(cls_dates_4, intSet);
    auto cls_dates_5 = py::class_<pd::HourLocator, plot::Locator,
               std::shared_ptr<pd::HourLocator>>(dm, "HourLocator");
    dates_008(cls_dates_5, intSet);
    auto cls_dates_6 = py::class_<pd::MinuteLocator, plot::Locator,
               std::shared_ptr<pd::MinuteLocator>>(dm, "MinuteLocator");
    dates_009(cls_dates_6, intSet);
    auto cls_dates_7 = py::class_<pd::SecondLocator, plot::Locator,
               std::shared_ptr<pd::SecondLocator>>(dm, "SecondLocator");
    dates_010(cls_dates_7, intSet);
    auto cls_dates_8 = py::class_<pd::MicrosecondLocator, plot::Locator,
               std::shared_ptr<pd::MicrosecondLocator>>(
        dm, "MicrosecondLocator");
    dates_011(cls_dates_8);
    auto cls_dates_9 = py::class_<pd::AutoDateLocator, plot::Locator,
               std::shared_ptr<pd::AutoDateLocator>>(
        dm, "AutoDateLocator");
    dates_012(cls_dates_9);
    auto cls_dates_10 = py::class_<PyRRuleLocator, plot::Locator,
               std::shared_ptr<PyRRuleLocator>>(dm, "RRuleLocator");
    // mpl dates.RRuleLocator — wraps a dateutil rrule/rrulewrapper.
    dates_013(cls_dates_10);
    auto cls_dates_11 = py::class_<pd::DateFormatter, plot::Formatter,
               std::shared_ptr<pd::DateFormatter>>(dm,
                                                   "DateFormatter");
    dates_014(cls_dates_11);
    auto cls_dates_12 = py::class_<pd::AutoDateFormatter, plot::Formatter,
               std::shared_ptr<pd::AutoDateFormatter>>(
        dm, "AutoDateFormatter");
    dates_015(cls_dates_12);
    auto cls_dates_13 = py::class_<pd::ConciseDateFormatter, plot::Formatter,
               std::shared_ptr<pd::ConciseDateFormatter>>(
        dm, "ConciseDateFormatter");
    // mpl signature: ConciseDateFormatter(locator=None, tz=None,
    // formats=None, offset_formats=None, zero_formats=None,
    // show_offset=True). The locator/tz args are accepted for
    // signature parity; labels are driven by set_locs like mpl.
    dates_016(cls_dates_13);
    auto cls_dates_14 = py::class_<pd::DateConverter,
               std::shared_ptr<pd::DateConverter>>(dm,
                                                   "DateConverter");
    // mpl dates.DateConverter / ConciseDateConverter.
    dates_017(cls_dates_14);
    auto cls_dates_15 = py::class_<pd::ConciseDateConverter, pd::DateConverter,
               std::shared_ptr<pd::ConciseDateConverter>>(
        dm, "ConciseDateConverter");
    dates_018(cls_dates_15);
    dates_019(dm);
    auto cls_dates_16 = py::class_<PyWeekday>(dm, "weekday");
    // mpl dateutil.rrule.weekday constants + helpers.
    dates_020(cls_dates_16);
    // mpl: MO..SU and MONDAY..SUNDAY are rrule.weekday instances.
    static const char* wdNames[] = {"MO", "TU", "WE", "TH",
                                    "FR", "SA", "SU"};
    static const char* wdLong[] = {"MONDAY", "TUESDAY", "WEDNESDAY",
                                   "THURSDAY", "FRIDAY", "SATURDAY",
                                   "SUNDAY"};
    py::tuple weekdays(7);
    for (int i = 0; i < 7; ++i) {
        py::object w = py::cast(PyWeekday{i, 0});
        dm.attr(wdNames[i]) = w;
        dm.attr(wdLong[i]) = w;
        weekdays[i] = w;
    }
    dm.attr("WEEKDAYS") = weekdays;
    // mpl frequency constants.
    dm.attr("YEARLY") = 0;   dm.attr("MONTHLY") = 1;
    dm.attr("WEEKLY") = 2;   dm.attr("DAILY") = 3;
    dm.attr("HOURLY") = 4;   dm.attr("MINUTELY") = 5;
    dm.attr("SECONDLY") = 6; dm.attr("MICROSECONDLY") = 7;
    // mpl time-unit constants.
    dm.attr("SEC_PER_MIN") = 60.0;
    dm.attr("SEC_PER_HOUR") = 3600.0;
    dm.attr("SEC_PER_DAY") = 86400.0;
    dm.attr("SEC_PER_WEEK") = 604800.0;
    dm.attr("MIN_PER_HOUR") = 60.0;
    dm.attr("MINUTES_PER_DAY") = 1440.0;
    dm.attr("HOURS_PER_DAY") = 24.0;
    dm.attr("DAYS_PER_WEEK") = 7.0;
    dm.attr("DAYS_PER_MONTH") = 30.0;
    dm.attr("DAYS_PER_YEAR") = 365.0;
    dm.attr("MONTHS_PER_YEAR") = 12.0;
    dm.attr("MUSECONDS_PER_DAY") = 86400000000.0;
    dm.attr("EPOCH_OFFSET") = 719163.0;
    dates_021(dm);
    // mpl DateLocator is the abstract base of date locators.
    dm.attr("DateLocator") = m.attr("Locator");
    dates_022(dm);
    dates_023(dm);
}

} // namespace vpbind
