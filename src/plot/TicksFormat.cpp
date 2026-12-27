// volcano/plot/TicksFormat.cpp — scalar/string formatter implementations
#include "volcano/plot/Ticks.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <format>
#include <numeric>
#include <set>
#include "TicksInternal.hpp"

namespace volcano::plot {

namespace {

/// mpl Formatter.fix_minus (axes.unicode_minus=True default): ASCII
/// '-' → U+2212. Kept in sync with render::fixMinus.
std::string fixMinusStr(std::string s) {
    std::string out;
    out.reserve(s.size());
    for (char c : s)
        if (c == '-') out += "\xe2\x88\x92";
        else out += c;
    return out;
}

} // namespace

// ─── Formatters ─────────────────────────────────────────────────────────────

std::string FixedFormatter::format(float, int pos) const {
    if (pos < 0 || static_cast<size_t>(pos) >= labels_.size()) return {};
    return labels_[static_cast<size_t>(pos)];
}

std::string FormatStrFormatter::format(float v, int) const {
    char buf[128];
    std::snprintf(buf, sizeof(buf), fmt_.c_str(), snapF64(v));
    return buf;
}

/// Format `v` per a Python str.format spec ('{x:.2f}' → spec ".2f").
/// Supports [[fill]align][sign][0][width][.prec][type] for numeric
/// types f/F/e/E/g/G/d/% plus empty spec (gFormat for floats).
static std::string pyFormatSpec(double v, std::string_view spec,
                                bool isInt) {
    size_t i = 0, n = spec.size();
    char fill = ' ', align = 0;
    if (i + 1 < n && (spec[i + 1] == '<' || spec[i + 1] == '>' ||
                      spec[i + 1] == '^' || spec[i + 1] == '=')) {
        fill = spec[i]; align = spec[i + 1]; i += 2;
    } else if (i < n && (spec[i] == '<' || spec[i] == '>' ||
                         spec[i] == '^' || spec[i] == '=')) {
        align = spec[i]; ++i;
    }
    char sign = 0;
    if (i < n && (spec[i] == '+' || spec[i] == '-' || spec[i] == ' '))
        sign = spec[i++];
    bool zeroPad = false;
    if (i < n && spec[i] == '0') { zeroPad = true; ++i; }
    int width = 0;
    while (i < n && std::isdigit(static_cast<unsigned char>(spec[i])))
        width = width * 10 + (spec[i++] - '0');
    int prec = -1;
    if (i < n && spec[i] == '.') {
        ++i; prec = 0;
        while (i < n && std::isdigit(static_cast<unsigned char>(spec[i])))
            prec = prec * 10 + (spec[i++] - '0');
    }
    char type = i < n ? spec[i] : '\0';

    // printf handles width for '<' (left) and plain '>' (right); '^',
    // '=' and custom fill chars are padded manually below.
    const bool manualPad = align == '^' || align == '=' ||
                           (align != 0 && fill != ' ') ||
                           (align != 0 && zeroPad);
    // Build a printf pattern for the numeric core.
    std::string pat = "%";
    if (align == '<' && !manualPad) pat += '-';
    if (sign) pat += sign;
    if (zeroPad && !manualPad) pat += '0';
    if (width > 0 && !manualPad) pat += std::to_string(width);
    if (prec >= 0) { pat += '.'; pat += std::to_string(prec); }
    char buf[128];
    bool appendPct = false;
    switch (type) {
    case 'd': case 'i': case 'n': case '\0':
        if (type == '\0' && !isInt) {
            pat += "g";
            std::snprintf(buf, sizeof(buf), pat.c_str(), v);
        } else {
            if (type == 'n') pat += "d"; else pat += "lld";
            std::snprintf(buf, sizeof(buf), pat.c_str(),
                          (long long)std::llround(v));
        }
        break;
    case 'e': case 'E': case 'f': case 'F': case 'g': case 'G':
        pat += type == 'F' ? 'f' : type;
        std::snprintf(buf, sizeof(buf), pat.c_str(), v);
        break;
    case '%':
        pat += 'f'; appendPct = true;
        std::snprintf(buf, sizeof(buf), pat.c_str(), v * 100.0);
        break;
    default:
        pat += 'g';
        std::snprintf(buf, sizeof(buf), pat.c_str(), v);
        break;
    }
    std::string out = buf;
    if (appendPct) out += '%';
    // fill/align for the cases printf can't express ('^', '=', custom
    // fill); '^' puts the extra pad on the right like Python.
    if (manualPad && int(out.size()) < width) {
        int pad = width - int(out.size());
        if (align == '^') {
            int l = pad / 2;
            out = std::string(l, fill) + out + std::string(pad - l, fill);
        } else if (align == '<') {
            out += std::string(pad, fill);
        } else if (align == '=' &&
                   (out.starts_with('-') || out.starts_with('+') ||
                    out.starts_with(' '))) {
            out = out.substr(0, 1) + std::string(pad, fill) +
                  out.substr(1);
        } else {
            out = std::string(pad, fill) + out;
        }
    }
    return out;
}

std::string StrMethodFormatter::format(float v, int pos) const {
    // mpl StrMethodFormatter: tmpl.format(x=v, pos=pos) — substitute
    // {x}, {pos} and their '{name:spec}' forms.
    std::string out;
    size_t i = 0;
    while (i < tmpl_.size()) {
        char c = tmpl_[i];
        if (c == '{') {
            if (i + 1 < tmpl_.size() && tmpl_[i + 1] == '{') {
                out += '{'; i += 2; continue;
            }
            auto close = tmpl_.find('}', i);
            if (close == std::string::npos) { out += c; ++i; continue; }
            std::string_view inner(&tmpl_[i + 1], close - i - 1);
            auto colon = inner.find(':');
            std::string_view name = inner.substr(0, colon);
            std::string_view spec =
                colon == std::string_view::npos ? "" : inner.substr(colon + 1);
            if (name == "x")
                // mpl _UnicodeMinusFormat applies fix_minus to the
                // substituted value (template literals keep '-').
                out += fixMinusStr(
                    spec.empty() ? gFormat(v)
                                 : pyFormatSpec(snapF64(v), spec, false));
            else if (name == "pos")
                out += spec.empty() ? std::to_string(pos)
                                    : pyFormatSpec(pos, spec, true);
            else
                out += "{" + std::string(inner) + "}";
            i = close + 1;
        } else if (c == '}' && i + 1 < tmpl_.size() &&
                   tmpl_[i + 1] == '}') {
            out += '}'; i += 2;
        } else {
            out += c; ++i;
        }
    }
    return out;
}

// ─── ScalarFormatter ────────────────────────────────────────────────────────

void ScalarFormatter::setLocs(std::span<const float> locs) {
    offset_ = 0.0f;
    sciExp_ = 0;
    decimals_ = -1;
    useSci_ = false;
    offsetText_.clear();
    if (locs.empty()) return;

    // Common decimal precision (matplotlib ScalarFormatter._set_format):
    // enough decimals to represent every tick exactly → uniform labels
    // like "1.0, 0.5, 0.0" instead of "1, 0.5, 0".
    {
        int d = 0;
        for (; d < 6; ++d) {
            float m = std::pow(10.0f, d);
            bool allInt = true;
            for (float v : locs) {
                float r = v * m;
                if (std::abs(r - std::round(r)) > 1e-4f * std::max(1.0f, std::abs(r))) { allInt = false; break; }
            }
            if (allInt) break;
        }
        decimals_ = (d < 6) ? d : -1;
    }

    float maxAbs = 0.0f, lo = locs.front(), hi = locs.front();
    for (float v : locs) {
        maxAbs = std::max(maxAbs, std::abs(v));
        lo = std::min(lo, v);
        hi = std::max(hi, v);
    }
    if (maxAbs <= 0.0f) return;
    int oom = static_cast<int>(std::floor(std::log10(maxAbs)));

    // Scientific notation: order of magnitude outside scilimits.
    if (forceSci || oom < scilimits.first || oom >= scilimits.second) {
        useSci_ = true;
        sciExp_ = oom;
        offsetText_ = useMathText
            ? std::format("$10^{{{}}}$", sciExp_)
            : std::format("1e{}", sciExp_);
        return;
    }

    // Offset mode (matplotlib): when the ticks cluster around a large
    // value, subtract the offset and show "+offset" at the axis end.
    if (useOffset && locs.size() > 1) {
        float mean = std::accumulate(locs.begin(), locs.end(), 0.0f) /
                     static_cast<float>(locs.size());
        float range = hi - lo;
        if (std::abs(mean) > 0.0f) {
            int om = static_cast<int>(std::floor(std::log10(std::abs(mean))));
            // Cluster: range is ≥2 decades smaller than the offset.
            if (range < std::pow(10.0f, om - 1) &&
                om >= scilimits.first && om < scilimits.second) {
                offset_ = std::floor(mean / std::pow(10.0f, om - 1)) *
                          std::pow(10.0f, om - 1);
                offsetText_ = useMathText
                    ? std::format("${:+g}$", offset_)
                    : std::format("{:+g}", offset_);
            }
        }
    }
}

std::string ScalarFormatter::format(float v, int) const {
    float val = v - offset_;
    if (useSci_) val = v / std::pow(10.0f, static_cast<float>(sciExp_));
    if (val == 0.0f) val = std::abs(val); // -0 → 0
    // Uniform precision in plain mode (matplotlib pads all labels to the
    // same decimals, e.g. "1.0, 0.5, 0.0").
    if (!useSci_ && decimals_ > 0)
        return std::format("{:.{}f}", val, decimals_);
    return gFormat(val);
}

} // namespace volcano::plot
