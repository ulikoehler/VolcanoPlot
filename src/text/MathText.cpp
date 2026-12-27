// volcano/text/MathText.cpp — matplotlib-style MathText (TeX subset)
// Public API — shared internals live in MathTextInternal.hpp.
#include "volcano/text/MathText.hpp"
#include "MathTextInternal.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <map>
#include <memory>
#include <string>

namespace volcano::text {

bool containsMath(std::string_view s) noexcept {
    return s.find('$') != std::string_view::npos;
}


// ─── Public API ────────────────────────────────────────────────────────────

MathFontset parseMathFontset(std::string_view name) noexcept {
    if (name == "dejavuserif") return MathFontset::DejaVuSerif;
    // dejavusans is the mpl default; cm/stix/stixsans/custom fall back
    // gracefully — only the DejaVu faces ship with the atlas pipeline.
    return MathFontset::DejaVuSans;
}

int mathSymbolIndex(std::string_view name) noexcept {
    // Strip a single leading backslash (mpl accepts "\alpha" too).
    if (!name.empty() && name.front() == '\\') name.remove_prefix(1);
    auto it = symbolMap().find(name);
    std::string_view utf8;
    if (it != symbolMap().end()) utf8 = it->second;
    else if (name.size() == 1) utf8 = name;
    else return -1;
    // Decode the first UTF-8 codepoint.
    const auto c0 = static_cast<unsigned char>(utf8[0]);
    if (c0 < 0x80) return c0;
    int cp = 0; int extra = 0;
    if ((c0 & 0xE0) == 0xC0)      { cp = c0 & 0x1F; extra = 1; }
    else if ((c0 & 0xF0) == 0xE0) { cp = c0 & 0x0F; extra = 2; }
    else if ((c0 & 0xF8) == 0xF0) { cp = c0 & 0x07; extra = 3; }
    else return -1;
    if (utf8.size() < size_t(extra) + 1) return -1;
    for (int i = 1; i <= extra; ++i)
        cp = (cp << 6) | (utf8[i] & 0x3F);
    return cp;
}


std::string mathTextToUnicode(std::string_view text) {
    std::string out;
    bool inMath = false;
    for (size_t i = 0; i < text.size(); ++i) {
        char ch = text[i];
        if (ch == '$') { inMath = !inMath; continue; }
        if (inMath && ch == '\\') {
            size_t j = i + 1;
            while (j < text.size() &&
                   std::isalpha(static_cast<unsigned char>(text[j])))
                ++j;
            auto name = text.substr(i + 1, j - i - 1);
            if (auto it = symbolMap().find(name); it != symbolMap().end())
                out += it->second;
            else
                out += name;          // unknown command → literal name
            i = j - 1;
            continue;
        }
        // Drop grouping braces and script operators (layout concerns).
        if (inMath && (ch == '{' || ch == '}' || ch == '_' || ch == '^'))
            continue;
        out += ch;
    }
    return out;
}

} // namespace volcano::text
