// tick_artists bindings — module registration (generated)
#include "../common.hpp"
#include "tick_artists_01.hpp"

namespace vpbind {

void register_tick_artists(py::module_& m) {
    // ── mpl tick artist handles ─────────────────────────────────
    // TickLabel: the Text-like objects mpl's get_xticklabels /
    // Axis.get_ticklabels return. Index -1 = the axis label itself.
    auto tickLabelSetText = [](PyTickLabel& t, const std::string& s) {
        if (t.index < 0) { t.as().label = s; t.touch(); return; }
        auto& tc = t.tc();
        if (t.minor) {
            // mpl routes minor set_text through the minor
            // formatter — install a FixedFormatter seeded with
            // the current labels.
            auto locs = axisTickLocs(*t.ax, t.isX, true);
            const auto& v = t.isX ? t.ax->viewport().x
                                  : t.ax->viewport().y;
            plot::LogFormatterSciNotation defFmt;
            plot::Formatter* f = tc.minorFormatter
                                     ? tc.minorFormatter.get()
                                     : &defFmt;
            f->setViewInterval(std::min(v.min, v.max),
                               std::max(v.min, v.max));
            f->setLocs(locs);
            std::vector<std::string> labels(locs.size());
            for (size_t i = 0; i < locs.size(); ++i)
                labels[i] = f->format(locs[i], int(i));
            if (t.index < (int)labels.size())
                labels[t.index] = s;
            tc.minorFormatter =
                std::make_shared<plot::FixedFormatter>(
                    std::move(labels));
        } else {
            // Pin positions to the current locs so the labels
            // array has a stable index, then overwrite ours.
            if (!tc.positions)
                tc.positions = axisMajorTickLocs(*t.ax, t.isX);
            if (!tc.labels ||
                tc.labels->size() < tc.positions->size()) {
                auto locs = *tc.positions;
                auto labels = axisTickLabels(*t.ax, t.isX, locs);
                labels.resize(tc.positions->size());
                tc.labels = std::move(labels);
            }
            if (t.index < (int)tc.labels->size())
                (*tc.labels)[t.index] = s;
            t.ax->markMajorTicksSet(t.isX);
        }
        t.touch();
    };
    auto cls_tick_artists_1 = py::class_<PyTickLabel>(m, "TickLabel");
    tick_artists_001(cls_tick_artists_1, m, tickLabelSetText);
    auto cls_tick_artists_2 = py::class_<PyTickLine>(m, "TickLine");
    // mpl tick-mark / grid-line Line2D handles.
    tick_artists_002(cls_tick_artists_2);
    auto cls_tick_artists_3 = py::class_<PyTick>(m, "Tick");
    // mpl Tick objects (Axis.get_major_ticks / get_minor_ticks).
    tick_artists_003(cls_tick_artists_3, tickLabelSetText);
}

} // namespace vpbind
