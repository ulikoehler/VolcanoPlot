// volcano/plot/RcInternal.hpp — shared helpers for Rc*.cpp
#pragma once

#include "volcano/plot/Rc.hpp"

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace volcano::plot {

inline std::string_view trim(std::string_view s) {
    while (!s.empty() && std::isspace(static_cast<unsigned char>(s.front())))
        s.remove_prefix(1);
    while (!s.empty() && std::isspace(static_cast<unsigned char>(s.back())))
        s.remove_suffix(1);
    return s;
}

inline bool parseBool(std::string_view v) {
    v = trim(v);
    if (v == "true" || v == "True" || v == "on" || v == "On" ||
        v == "yes" || v == "1") return true;
    return false;
}

inline bool isBoolValue(std::string_view v) {
    v = trim(v);
    return v == "true" || v == "True" || v == "false" || v == "False" ||
           v == "on" || v == "On" || v == "off" || v == "Off" ||
           v == "yes" || v == "no" || v == "1" || v == "0" ||
           v == "line" || v == "none" || v == "None";
}

inline bool parseFloat(std::string_view v, float& out) {
    v = trim(v);
    std::string s(v);
    char* end = nullptr;
    out = std::strtof(s.c_str(), &end);
    return end == s.c_str() + s.size() && end != s.c_str();
}

/// matplotlib named font sizes are relative to font.size (default 10).
inline bool parseFontSize(std::string_view v, float base, float& out) {
    v = trim(v);
    static const std::pair<std::string_view, float> named[] = {
        {"xx-small", 0.579f}, {"x-small", 0.694f}, {"small", 0.833f},
        {"medium", 1.0f},     {"large", 1.2f},     {"x-large", 1.44f},
        {"xx-large", 1.728f}, {"larger", 1.2f},    {"smaller", 0.833f},
    };
    for (auto [name, scale] : named) {
        if (v == name) { out = base * scale; return true; }
    }
    return parseFloat(v, out);
}

inline std::optional<Color> parseColor(std::string_view v) {
    v = trim(v);
    if (v.empty()) return std::nullopt;
    if (auto c = Color::parse(v)) return c;
    // .mplstyle files use bare hex without '#'.
    bool hexDigits = std::all_of(v.begin(), v.end(), [](char c) {
        return std::isxdigit(static_cast<unsigned char>(c));
    });
    if (hexDigits && (v.size() == 6 || v.size() == 8 || v.size() == 3)) {
        std::string s = "#" + std::string(v);
        return Color::parse(s);
    }
    return std::nullopt;
}

/// Extract atoms (quoted strings or bare tokens) from a "[a, b, c]" list.
inline std::vector<std::string> listAtoms(std::string_view list) {
    std::vector<std::string> out;
    size_t i = 0;
    while (i < list.size()) {
        char c = list[i];
        if (c == '\'' || c == '"') {
            auto q2 = list.find(c, i + 1);
            if (q2 == std::string_view::npos) break;
            out.emplace_back(list.substr(i + 1, q2 - i - 1));
            i = q2 + 1;
        } else if (!std::isspace(static_cast<unsigned char>(c)) && c != ',') {
            size_t e = i;
            while (e < list.size() && list[e] != ',') ++e;
            auto tok = trim(list.substr(i, e - i));
            if (!tok.empty()) out.emplace_back(tok);
            i = e;
        } else ++i;
    }
    return out;
}

inline void applyCycleKey(CycleProps& p, std::string_view key, std::string_view val) {
    if (key == "color" || key == "c") {
        if (auto c = parseColor(val)) p.color = *c;
    } else if (key == "linestyle" || key == "ls") {
        if (auto s = lineStyleFromString(val)) p.lineStyle = *s;
    } else if (key == "linewidth" || key == "lw") {
        float w;
        if (parseFloat(val, w)) p.lineWidth = w;
    } else if (key == "marker") {
        if (val.size() >= 2 && val.front() == '$' && val.back() == '$')
            p.markerTex = std::string(val.substr(1, val.size() - 2));
        else if (val.size() == 1)
            if (auto m = markerFromChar(val[0])) p.marker = *m;
    }
}

/// Parse one "cycler(...)" term supporting both
/// cycler('color', [...]) and cycler(color=[...], ls=[...]) key forms.
/// Equal-length lists zip; a length-1 list broadcasts (matplotlib).
inline std::vector<CycleProps> parseCyclerTerm(std::string_view term) {
    auto lp = term.find('(');
    auto rp = term.rfind(')');
    if (lp == std::string_view::npos || rp <= lp) return {};
    std::string_view body = term.substr(lp + 1, rp - lp - 1);

    struct KeyList { std::string key; std::vector<std::string> atoms; };
    std::vector<KeyList> lists;
    size_t i = 0;
    while (i < body.size()) {
        auto lb = body.find('[', i);
        if (lb == std::string_view::npos) break;
        auto rb = body.find(']', lb);
        if (rb == std::string_view::npos) break;
        // Key precedes the list: skip spaces/commas, then either a quoted
        // name ('color', [..]) or an identifier followed by '=' (key=[..]).
        size_t e = lb;
        while (e > 0 && (std::isspace(static_cast<unsigned char>(body[e - 1])) ||
                         body[e - 1] == ',')) --e;
        std::string key;
        if (e > 0 && (body[e - 1] == '\'' || body[e - 1] == '"')) {
            size_t qc = e - 1;                      // closing quote
            auto qo = body.rfind(body[qc], qc - 1); // opening quote
            if (qo != std::string_view::npos)
                key = std::string(body.substr(qo + 1, qc - qo - 1));
        } else if (e > 0 && body[e - 1] == '=') {
            size_t ke = e - 1;
            while (ke > 0 && std::isspace(static_cast<unsigned char>(body[ke - 1]))) --ke;
            size_t ks = ke;
            while (ks > 0 && (std::isalnum(static_cast<unsigned char>(body[ks - 1])) ||
                              body[ks - 1] == '_')) --ks;
            key = std::string(body.substr(ks, ke - ks));
        }
        if (!key.empty()) {
            for (auto& ch : key) ch = static_cast<char>(
                std::tolower(static_cast<unsigned char>(ch)));
            lists.push_back({std::move(key),
                             listAtoms(body.substr(lb + 1, rb - lb - 1))});
        }
        i = rb + 1;
    }
    if (lists.empty()) return {};

    size_t len = 0;
    for (auto& kl : lists) len = std::max(len, kl.atoms.size());
    if (len == 0) return {};
    for (auto& kl : lists)
        if (kl.atoms.size() != 1 && kl.atoms.size() != len) return {};

    std::vector<CycleProps> out(len);
    for (auto& kl : lists) {
        for (size_t j = 0; j < len; ++j) {
            const auto& atom = kl.atoms[kl.atoms.size() == 1 ? 0 : j];
            applyCycleKey(out[j], kl.key, atom);
        }
    }
    return out;
}

/// Parse a prop_cycle expression into a Cycler. Supports:
///   cycler('color', ['a1b2c3', '#ff0000', 'red'])
///   cycler(color=[...], linestyle=[...])
///   cycler('color',[...]) * cycler('linestyle',[...])   (outer product)
///   cycler(...) + cycler(...)                           (concatenation)
///   ['#ff0000', ...]                                    (color list)
inline Cycler parsePropCycle(std::string_view v) {
    if (v.find("cycler") == std::string_view::npos) {
        // Plain color list.
        auto lb = v.find('[');
        auto rb = v.rfind(']');
        if (lb == std::string_view::npos || rb <= lb) return {};
        std::vector<Color> colors;
        for (auto& a : listAtoms(v.substr(lb + 1, rb - lb - 1)))
            if (auto c = parseColor(a)) colors.push_back(*c);
        return Cycler::ofColors(std::move(colors));
    }

    // Split on top-level '*'/'+' operators.
    Cycler result;
    char op = 0;
    int depth = 0;
    size_t start = 0;
    for (size_t i = 0; i <= v.size(); ++i) {
        char c = i < v.size() ? v[i] : '\0';
        if (c == '(' || c == '[') ++depth;
        else if (c == ')' || c == ']') --depth;
        if (i == v.size() || (depth == 0 && (c == '*' || c == '+'))) {
            auto term = parseCyclerTerm(trim(v.substr(start, i - start)));
            auto tc = Cycler::ofEntries(std::move(term));
            if (op == '*') result = result * tc;
            else result = result + tc; // first term or '+'
            if (i < v.size()) op = c;
            start = i + 1;
        }
    }
    return result;
}

inline bool applyColor(AxisStyle& ax, std::string_view v) {
    auto c = parseColor(v);
    if (!c) return false;
    ax.color = *c;
    ax.labelColor = *c;
    return true;
}

} // namespace volcano::plot
