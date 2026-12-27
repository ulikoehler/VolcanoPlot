// volcano/plot/Serialize.cpp — Figure ↔ JSON round-trip
//
// Hand-rolled minimal JSON writer/parser (no external dependency).
// Covers: figure grid + dpi + title, grid-placement axes with viewport,
// axis labels/title, scales, legend visibility, axis grids, and the
// series layers line / scatter / bar / errorbar.

#include "volcano/plot/Serialize.hpp"

#include "volcano/plot/Axes.hpp"
#include "volcano/plot/Plot.hpp"
#include "volcano/plot/plots/LinePlot.hpp"
#include "volcano/plot/plots/ScatterPlot.hpp"
#include "volcano/plot/plots/BarPlot.hpp"
#include "volcano/plot/plots/ErrorbarPlot.hpp"

#include <format>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <sstream>
#include <variant>

namespace volcano::plot {
namespace {

// ─── Writer helpers ─────────────────────────────────────────────────────────

void esc(std::string& out, std::string_view s) {
    out += '"';
    for (char c : s) {
        switch (c) {
        case '"':  out += "\\\""; break;
        case '\\': out += "\\\\"; break;
        case '\n': out += "\\n"; break;
        case '\t': out += "\\t"; break;
        case '\r': out += "\\r"; break;
        default:
            if (static_cast<unsigned char>(c) < 0x20)
                out += std::format("\\u{:04x}", c);
            else out += c;
        }
    }
    out += '"';
}

void num(std::string& out, double v) {
    if (!std::isfinite(v)) { out += "null"; return; }
    char buf[40];
    auto [p, ec] = std::to_chars(buf, buf + sizeof(buf), v,
                                 std::chars_format::general);
    out.append(buf, p);
}

std::string hexOf(Color c) {
    auto ch = [](float f) {
        return std::clamp(int(std::lround(f * 255.0f)), 0, 255);
    };
    char buf[10];
    std::snprintf(buf, sizeof(buf), "#%02x%02x%02x%02x",
                  ch(c.r), ch(c.g), ch(c.b), ch(c.a));
    return buf;
}

const char* scaleName(ScaleKind k) {
    switch (k) {
    case ScaleKind::Linear:   return "linear";
    case ScaleKind::Log:      return "log";
    case ScaleKind::Symlog:   return "symlog";
    case ScaleKind::Logit:    return "logit";
    case ScaleKind::Asinh:    return "asinh";
    case ScaleKind::Mercator: return "mercator";
    default:                  return "linear";
    }
}

const char* lineStyleName(LineStyle ls) {
    switch (ls) {
    case LineStyle::Dashed:  return "dashed";
    case LineStyle::Dotted:  return "dotted";
    case LineStyle::DashDot: return "dashdot";
    case LineStyle::None:    return "none";
    default:                 return "solid";
    }
}

const char* drawStyleName(DrawStyle d) {
    switch (d) {
    case DrawStyle::StepsPre:  return "steps-pre";
    case DrawStyle::StepsMid:  return "steps-mid";
    case DrawStyle::StepsPost: return "steps-post";
    default:                   return "default";
    }
}

void writeColor(std::string& out, const char* key, Color c, bool skipAuto) {
    if (skipAuto && c.a == 0.0f) return;   // autoColor sentinel
    out += ",\""; out += key; out += "\":\""; out += hexOf(c); out += '"';
}

void writeSeries(std::string& out, const Series2D& s) {
    out += "\"points\":[";
    for (size_t i = 0; i < s.points.size(); ++i) {
        if (i) out += ',';
        out += '['; num(out, s.points[i].x); out += ','; num(out, s.points[i].y);
        out += ']';
    }
    out += ']';
    if (!s.label.empty()) { out += ",\"label\":"; esc(out, s.label); }
    writeColor(out, "color", s.color, true);
    if (s.size != 6.0f) { out += ",\"size\":"; num(out, s.size); }
    if (!s.markerTex.empty()) { out += ",\"markerTex\":"; esc(out, s.markerTex); }
    else {
        out += ",\"marker\":"; num(out, static_cast<int>(s.marker));
        if (s.markerFill != MarkerFill::Full)
            { out += ",\"markerFill\":"; num(out, int(s.markerFill)); }
        if (s.markerNumsides != 5)
            { out += ",\"markerNumsides\":"; num(out, s.markerNumsides); }
        if (s.markerAngle != 0.0f)
            { out += ",\"markerAngle\":"; num(out, s.markerAngle); }
    }
    if (s.lineStyle != LineStyle::Solid)
        { out += ",\"lineStyle\":\""; out += lineStyleName(s.lineStyle); out += '"'; }
    if (!s.dashes.empty()) {
        out += ",\"dashes\":[";
        for (size_t i = 0; i < s.dashes.size(); ++i) {
            if (i) out += ','; num(out, s.dashes[i]);
        }
        out += ']';
    }
    if (s.lineWidth != 1.5f) { out += ",\"lineWidth\":"; num(out, s.lineWidth); }
    if (s.drawStyle != DrawStyle::Default)
        { out += ",\"drawStyle\":\""; out += drawStyleName(s.drawStyle); out += '"'; }
    if (!s.usePropCycle) out += ",\"usePropCycle\":false";
}

std::string plotToJson(const IPlot& p) {
    std::string out;
    if (auto* l = dynamic_cast<const LinePlot*>(&p)) {
        out += "{\"type\":\"line\",";
        writeSeries(out, l->series());
    } else if (auto* sc = dynamic_cast<const ScatterPlot*>(&p)) {
        out += "{\"type\":\"scatter\",";
        writeSeries(out, sc->series());
    } else if (auto* b = dynamic_cast<const BarPlot*>(&p)) {
        const auto& d = b->data();
        out += "{\"type\":\"bar\",\"heights\":[";
        for (size_t i = 0; i < d.heights.size(); ++i) {
            if (i) out += ','; num(out, d.heights[i]);
        }
        out += ']';
        if (d.width != 0.8f) { out += ",\"width\":"; num(out, d.width); }
        if (d.horizontal) out += ",\"horizontal\":true";
        if (!d.labels.empty()) {
            out += ",\"labels\":[";
            for (size_t i = 0; i < d.labels.size(); ++i) {
                if (i) out += ','; esc(out, d.labels[i]);
            }
            out += ']';
        }
        if (!d.colors.empty()) {
            out += ",\"colors\":[";
            for (size_t i = 0; i < d.colors.size(); ++i) {
                if (i) out += ','; out += '"'; out += hexOf(d.colors[i]); out += '"';
            }
            out += ']';
        }
    } else if (auto* e = dynamic_cast<const ErrorbarPlot*>(&p)) {
        const auto& c = e->config();
        out += "{\"type\":\"errorbar\",\"x\":[";
        for (size_t i = 0; i < e->xs().size(); ++i) {
            if (i) out += ','; num(out, e->xs()[i]);
        }
        out += "],\"y\":[";
        for (size_t i = 0; i < e->ys().size(); ++i) {
            if (i) out += ','; num(out, e->ys()[i]);
        }
        out += ']';
        auto arr = [&](const char* k, const std::vector<float>& v) {
            if (v.empty()) return;
            out += ",\""; out += k; out += "\":[";
            for (size_t i = 0; i < v.size(); ++i) {
                if (i) out += ','; num(out, v[i]);
            }
            out += ']';
        };
        arr("xerr", c.xerr); arr("yerr", c.yerr);
        arr("xerrLower", c.xerrLower); arr("xerrUpper", c.xerrUpper);
        arr("yerrLower", c.yerrLower); arr("yerrUpper", c.yerrUpper);
        writeColor(out, "color", c.color, false);
        writeColor(out, "errorbarColor", c.errorbarColor, false);
        if (!c.drawLine) out += ",\"drawLine\":false";
        if (!c.drawMarker) out += ",\"drawMarker\":false";
        if (!c.drawCaps) out += ",\"drawCaps\":false";
        if (c.capSize != 3.0f) { out += ",\"capSize\":"; num(out, c.capSize); }
        if (c.errorevery != 1) { out += ",\"errorevery\":"; num(out, c.errorevery); }
        if (!c.label.empty()) { out += ",\"label\":"; esc(out, c.label); }
    } else {
        return {};
    }
    out += '}';
    return out;
}

} // namespace

std::string figureToJson(const Figure& fig) {
    std::string out = "{\"version\":1,\"grid\":{\"rows\":";
    out += std::to_string(fig.grid().rows());
    out += ",\"cols\":" + std::to_string(fig.grid().cols()) + '}';
    const auto& fs = fig.style();
    if (fs.dpi != 100.0f) { out += ",\"dpi\":"; num(out, fs.dpi); }
    if (!fs.title.text.empty()) { out += ",\"title\":"; esc(out, fs.title.text); }
    if (fs.faceColor.a != 1.0f || fs.faceColor.r != 1.0f ||
        fs.faceColor.g != 1.0f || fs.faceColor.b != 1.0f)
        { out += ",\"faceColor\":\""; out += hexOf(fs.faceColor); out += '"'; }
    out += ",\"axes\":[";
    bool first = true;
    for (const auto& pl : fig.placements()) {
        if (pl.mode != PlacementMode::Grid) continue;
        if (!first) out += ',';
        first = false;
        const Axes& ax = *pl.axes;
        const auto& st = ax.style();
        out += "{\"row\":" + std::to_string(pl.spec.row)
             + ",\"col\":" + std::to_string(pl.spec.col)
             + ",\"rowSpan\":" + std::to_string(pl.spec.rowSpan)
             + ",\"colSpan\":" + std::to_string(pl.spec.colSpan);
        const auto& vp = ax.viewport();
        out += ",\"viewport\":{\"xMin\":"; num(out, vp.x.min);
        out += ",\"xMax\":"; num(out, vp.x.max);
        out += ",\"yMin\":"; num(out, vp.y.min);
        out += ",\"yMax\":"; num(out, vp.y.max); out += '}';
        if (!st.xAxis.label.empty()) { out += ",\"xlabel\":"; esc(out, st.xAxis.label); }
        if (!st.yAxis.label.empty()) { out += ",\"ylabel\":"; esc(out, st.yAxis.label); }
        if (!st.title.text.empty()) { out += ",\"title\":"; esc(out, st.title.text); }
        if (!ax.xscale().isLinear())
            { out += ",\"xscale\":\""; out += scaleName(ax.xscale().kind); out += '"'; }
        if (!ax.yscale().isLinear())
            { out += ",\"yscale\":\""; out += scaleName(ax.yscale().kind); out += '"'; }
        if (st.legend.visible) out += ",\"legend\":true";
        if (st.xAxis.grid) out += ",\"xgrid\":true";
        if (st.yAxis.grid) out += ",\"ygrid\":true";
        out += ",\"plots\":[";
        bool fp = true;
        for (const auto& p : ax.plots()) {
            auto j = plotToJson(*p);
            if (j.empty()) continue;
            if (!fp) out += ',';
            fp = false;
            out += j;
        }
        out += "]}";
    }
    out += "]}";
    return out;
}

bool saveFigureJson(const Figure& fig, const std::filesystem::path& path) {
    std::ofstream f(path, std::ios::binary | std::ios::trunc);
    if (!f) return false;
    f << figureToJson(fig);
    return f.good();
}

std::unique_ptr<Figure> loadFigureJson(const std::filesystem::path& path) {
    std::ifstream f(path, std::ios::binary);
    if (!f) return nullptr;
    std::stringstream ss;
    ss << f.rdbuf();
    return figureFromJson(ss.str());
}

} // namespace volcano::plot
