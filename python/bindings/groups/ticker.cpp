// ticker bindings — module registration (generated)
#include "../common.hpp"
#include "ticker_01.hpp"

namespace vpbind {

// ── mpl ticker: Locator / Formatter hierarchies ──
// mpl TickHelper bookkeeping — axis/view/data interval + locs state
// kept in a side table so every Locator/Formatter gets it.
struct TickerState {
    py::object axis;
    double vmin = 0.0, vmax = 1.0;
    double dvmin = 0.0, dvmax = 1.0;
    py::object locs;
};

void register_ticker(py::module_& m) {
    static auto* tickerStates =
        new std::unordered_map<const void*, TickerState>();
    auto tsFor = [](const void* p) -> TickerState& {
        return (*tickerStates)[p];
    };
    auto cls_ticker_1 = py::class_<plot::Locator, std::shared_ptr<plot::Locator>>(m,
                                                            "Locator");
    // mpl Locator.tick_values(vmin, vmax): floats for numeric
    // locators; datetimes (or floats) for date locators.
    ticker_001(cls_ticker_1, tsFor);
    auto cls_ticker_2 = py::class_<plot::Formatter, std::shared_ptr<plot::Formatter>>(
        m, "Formatter");
    ticker_002(cls_ticker_2, tsFor);
    auto cls_ticker_3 = py::class_<plot::NullLocator, plot::Locator,
               std::shared_ptr<plot::NullLocator>>(m, "NullLocator");
    ticker_003(cls_ticker_3);
    auto cls_ticker_4 = py::class_<plot::FixedLocator, plot::Locator,
               std::shared_ptr<plot::FixedLocator>>(m, "FixedLocator");
    ticker_004(cls_ticker_4);
    auto cls_ticker_5 = py::class_<plot::LinearLocator, plot::Locator,
               std::shared_ptr<plot::LinearLocator>>(m, "LinearLocator");
    ticker_005(cls_ticker_5);
    auto cls_ticker_6 = py::class_<plot::MultipleLocator, plot::Locator,
               std::shared_ptr<plot::MultipleLocator>>(m,
                                                       "MultipleLocator");
    ticker_006(cls_ticker_6);
    auto cls_ticker_7 = py::class_<plot::IndexLocator, plot::Locator,
               std::shared_ptr<plot::IndexLocator>>(m, "IndexLocator");
    ticker_007(cls_ticker_7);
    auto cls_ticker_8 = py::class_<plot::MaxNLocator, plot::Locator,
               std::shared_ptr<plot::MaxNLocator>>(m, "MaxNLocator");
    ticker_008(cls_ticker_8);
    auto cls_ticker_9 = py::class_<plot::AutoLocator, plot::MaxNLocator,
               std::shared_ptr<plot::AutoLocator>>(m, "AutoLocator");
    ticker_009(cls_ticker_9);
    auto cls_ticker_10 = py::class_<plot::LogLocator, plot::Locator,
               std::shared_ptr<plot::LogLocator>>(m, "LogLocator");
    ticker_010(cls_ticker_10);
    auto cls_ticker_11 = py::class_<plot::SymmetricalLogLocator, plot::Locator,
               std::shared_ptr<plot::SymmetricalLogLocator>>(
        m, "SymmetricalLogLocator");
    ticker_011(cls_ticker_11);
    auto cls_ticker_12 = py::class_<plot::LogitLocator, plot::Locator,
               std::shared_ptr<plot::LogitLocator>>(m, "LogitLocator");
    ticker_012(cls_ticker_12);
    auto cls_ticker_13 = py::class_<plot::AutoMinorLocator, plot::Locator,
               std::shared_ptr<plot::AutoMinorLocator>>(m,
                                                        "AutoMinorLocator");
    ticker_013(cls_ticker_13);
    auto cls_ticker_14 = py::class_<plot::NullFormatter, plot::Formatter,
               std::shared_ptr<plot::NullFormatter>>(m, "NullFormatter");
    ticker_014(cls_ticker_14);
    auto cls_ticker_15 = py::class_<plot::FixedFormatter, plot::Formatter,
               std::shared_ptr<plot::FixedFormatter>>(m, "FixedFormatter");
    ticker_015(cls_ticker_15);
    auto cls_ticker_16 = py::class_<plot::FuncFormatter, plot::Formatter,
               std::shared_ptr<plot::FuncFormatter>>(m, "FuncFormatter");
    ticker_016(cls_ticker_16);
    auto cls_ticker_17 = py::class_<plot::FormatStrFormatter, plot::Formatter,
               std::shared_ptr<plot::FormatStrFormatter>>(
        m, "FormatStrFormatter");
    ticker_017(cls_ticker_17);
    auto cls_ticker_18 = py::class_<plot::StrMethodFormatter, plot::Formatter,
               std::shared_ptr<plot::StrMethodFormatter>>(
        m, "StrMethodFormatter");
    ticker_018(cls_ticker_18);
    auto cls_ticker_19 = py::class_<plot::ScalarFormatter, plot::Formatter,
               std::shared_ptr<plot::ScalarFormatter>>(m,
                                                       "ScalarFormatter");
    ticker_019(cls_ticker_19);
    auto cls_ticker_20 = py::class_<plot::LogFormatter, plot::Formatter,
               std::shared_ptr<plot::LogFormatter>>(m, "LogFormatter");
    ticker_020(cls_ticker_20);
    auto cls_ticker_21 = py::class_<plot::LogFormatterExponent, plot::LogFormatter,
               std::shared_ptr<plot::LogFormatterExponent>>(
        m, "LogFormatterExponent");
    ticker_021(cls_ticker_21);
    auto cls_ticker_22 = py::class_<plot::LogFormatterMathtext, plot::LogFormatter,
               std::shared_ptr<plot::LogFormatterMathtext>>(
        m, "LogFormatterMathtext");
    ticker_022(cls_ticker_22);
    auto cls_ticker_23 = py::class_<plot::LogFormatterSciNotation, plot::LogFormatter,
               std::shared_ptr<plot::LogFormatterSciNotation>>(
        m, "LogFormatterSciNotation");
    ticker_023(cls_ticker_23);
    auto cls_ticker_24 = py::class_<plot::LogitFormatter, plot::Formatter,
               std::shared_ptr<plot::LogitFormatter>>(m, "LogitFormatter");
    ticker_024(cls_ticker_24);
    auto cls_ticker_25 = py::class_<plot::EngFormatter, plot::Formatter,
               std::shared_ptr<plot::EngFormatter>>(m, "EngFormatter");
    ticker_025(cls_ticker_25);
    auto cls_ticker_26 = py::class_<plot::PercentFormatter, plot::Formatter,
               std::shared_ptr<plot::PercentFormatter>>(m,
                                                        "PercentFormatter");
    ticker_026(cls_ticker_26);
    auto cls_ticker_27 = py::class_<plot::AsinhLocator, plot::Locator,
               std::shared_ptr<plot::AsinhLocator>>(m, "AsinhLocator");
    ticker_027(cls_ticker_27);
    ticker_028(m);
}

} // namespace vpbind
