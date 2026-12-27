// volcano/text/MathText.cpp — matplotlib-style MathText (TeX subset)
// layoutMathText entry point — shared internals live in
// MathTextInternal.hpp.
#include "volcano/text/MathText.hpp"
#include "MathTextInternal.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <map>
#include <memory>
#include <string>

namespace volcano::text {

MathLayout layoutMathText(std::string_view text, float baseScale,
                          const MeasureFn& measure,
                          MathFontset fontset,
                          const MeasureFn& measureAlt) {
    MathLayout out;
    Ctx ctx{measure, measureAlt ? &measureAlt : nullptr, 0, baseScale};
    Ctx mathCtx = ctx;
    mathCtx.mathFace = (fontset == MathFontset::DejaVuSerif) ? 1 : 0;
    auto h = std::make_unique<HBox>();

    // Split into plain and $...$ math segments.
    size_t pos = 0;
    while (pos < text.size()) {
        size_t dollar = text.find('$', pos);
        if (dollar == std::string_view::npos) {
            auto seg = text.substr(pos);
            if (!seg.empty())
                h->kids.push_back(layoutSegment(seg, false, ctx));
            break;
        }
        if (dollar > pos) {
            auto seg = text.substr(pos, dollar - pos);
            if (!seg.empty())
                h->kids.push_back(layoutSegment(seg, false, ctx));
        }
        size_t close = text.find('$', dollar + 1);
        if (close == std::string_view::npos) {
            // Unmatched '$' — render the rest literally.
            h->kids.push_back(layoutSegment(text.substr(dollar), false, ctx));
            break;
        }
        auto seg = text.substr(dollar + 1, close - dollar - 1);
        h->kids.push_back(layoutSegment(seg, true, mathCtx));
        pos = close + 1;
    }

    float w = 0, asc = 0, desc = 0;
    for (const auto& k : h->kids) {
        w += k->w;
        asc = std::max(asc, k->h);
        desc = std::max(desc, k->d);
    }
    h->w = w; h->h = asc; h->d = desc;

    h->emit(out, 0.0f, 0.0f);
    out.width = w;
    out.ascent = asc;
    out.descent = desc;
    return out;
}

} // namespace volcano::text
