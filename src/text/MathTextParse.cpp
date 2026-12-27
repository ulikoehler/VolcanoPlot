// volcano/text/MathText.cpp — matplotlib-style MathText (TeX subset)
// Parser translation unit — shared internals live in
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

// The renderer's base font size in pixels at scale 1.0.
static constexpr float kBaseFontPx = 16.0f;


// ─── Parser ────────────────────────────────────────────────────────────────

namespace {

struct Parser {
    std::string_view s;
    size_t pos = 0;
    const Ctx& ctx;

    char peek() const { return pos < s.size() ? s[pos] : '\0'; }
    bool eof() const { return pos >= s.size(); }

    void skipSpaces() { while (peek() == ' ' || peek() == '\t') ++pos; }

    // One UTF-8 codepoint length starting at pos.
    size_t cpLen() const {
        unsigned char c = static_cast<unsigned char>(s[pos]);
        size_t len = (c < 0x80) ? 1 : (c < 0xE0) ? 2 : (c < 0xF0) ? 3 : 4;
        return std::min(len, s.size() - pos);
    }

    float em(float rel) const { return kBaseFontPx * ctx.baseScale * rel; }

    BoxPtr runBox(std::string text, float rel) {
        auto b = std::make_unique<RunBox>();
        b->text = std::move(text);
        b->rel = rel;
        b->face = ctx.mathFace;
        auto m = ctx.measureFace(b->text, ctx.baseScale * rel);
        b->w = m.width;
        b->h = m.ascent;
        b->d = m.height - m.ascent;
        return b;
    }

    BoxPtr spaceBox(float emWidth, float rel) {
        auto b = std::make_unique<SpaceBox>();
        b->w = emWidth * em(rel);
        return b;
    }

    // Parse a required argument: {group} or a single token.
    BoxPtr parseArg(float rel) {
        skipSpaces();
        if (peek() == '{') { ++pos; return parseGroup('}', rel); }
        if (peek() == '\\') return parseCommand(rel);
        if (eof()) return spaceBox(0.0f, rel);
        size_t start = pos;
        pos += cpLen();
        return runBox(std::string(s.substr(start, pos - start)), rel);
    }

    void finishHBox(HBox& h) {
        h.w = 0; h.h = 0; h.d = 0;
        for (const auto& k : h.kids) {
            h.w += k->w;
            h.h = std::max(h.h, k->h);
            h.d = std::max(h.d, k->d);
        }
    }

    // Parse until `close` (consumed) or end of input.
    BoxPtr parseGroup(char close, float rel) {
        auto h = std::make_unique<HBox>();
        while (!eof() && peek() != close) {
            auto atom = parseAtom(rel);
            if (!atom) break;
            h->kids.push_back(std::move(atom));
        }
        if (peek() == close) ++pos;
        finishHBox(*h);
        return h;
    }

    // Parse one atom plus any trailing ^/_ scripts.
    BoxPtr parseAtom(float rel) {
        BoxPtr base;
        if (peek() == '{') {
            ++pos;
            base = parseGroup('}', rel);
        } else if (peek() == '\\') {
            base = parseCommand(rel);
        } else if (peek() == '^' || peek() == '_') {
            base = spaceBox(0.0f, rel);  // script with empty base
        } else {
            size_t start = pos;
            while (!eof() && peek() != '^' && peek() != '_' &&
                   peek() != '{' && peek() != '}' && peek() != '\\' &&
                   peek() != ' ' && peek() != '\t' && peek() != '$')
                pos += cpLen();
            if (pos == start) { ++pos; return spaceBox(0.0f, rel); }
            base = runBox(std::string(s.substr(start, pos - start)), rel);
        }
        // Trailing scripts (sup and/or sub, either order).
        BoxPtr sup, sub;
        for (;;) {
            if (peek() == '^') { ++pos; sup = parseArg(rel * 0.7f); }
            else if (peek() == '_') { ++pos; sub = parseArg(rel * 0.7f); }
            else break;
        }
        if (!sup && !sub) return base;
        if (auto* rb = dynamic_cast<RunBox*>(base.get());
            rb && rb->bigOp && rb->limits) {
            auto b = std::make_unique<BigOpBox>();
            float e = em(rel);
            float gap = 0.25f * e;
            b->sup = std::move(sup);
            b->sub = std::move(sub);
            if (b->sup)
                b->supBase = -(rb->h + gap + b->sup->d);
            if (b->sub)
                b->subBase = rb->d + gap + b->sub->h;
            float opW = rb->w;
            b->w = std::max({opW, b->sup ? b->sup->w : 0.0f,
                             b->sub ? b->sub->w : 0.0f});
            b->h = rb->h;
            b->d = rb->d;
            if (b->sup) b->h = std::max(b->h, -b->supBase + b->sup->h);
            if (b->sub) b->d = std::max(b->d, b->subBase + b->sub->d);
            b->op = std::move(base);
            return b;
        }
        auto sb = std::make_unique<ScriptBox>();
        float e = em(rel);
        sb->supShift = -0.45f * e;   // up
        sb->subShift = +0.30f * e;   // down
        sb->base = std::move(base);
        sb->sup = std::move(sup);
        sb->sub = std::move(sub);
        float supW = sb->sup ? sb->sup->w : 0.0f;
        float subW = sb->sub ? sb->sub->w : 0.0f;
        sb->w = sb->base->w + std::max(supW, subW);
        sb->h = sb->base->h;
        sb->d = sb->base->d;
        if (sb->sup) sb->h = std::max(sb->h, -sb->supShift + sb->sup->h);
        if (sb->sub) sb->d = std::max(sb->d, sb->subShift + sb->sub->d);
        return sb;
    }

    // True when the next token is exactly command `n` (not consumed).
    bool atCmd(std::string_view n) const {
        if (peek() != '\\') return false;
        size_t i = pos + 1, e = i + n.size();
        return e <= s.size() && s.substr(i, n.size()) == n &&
               (e >= s.size() ||
                !std::isalpha(static_cast<unsigned char>(s[e])));
    }

    // Consume one delimiter token after \left/\right/\big… and return
    // its glyph text ("" for '.').
    std::string readDelim() {
        skipSpaces();
        if (eof()) return {};
        if (peek() == '.') { ++pos; return {}; }
        if (peek() == '\\') {
            ++pos;
            size_t st = pos;
            if (std::isalpha(static_cast<unsigned char>(peek()))) {
                while (std::isalpha(static_cast<unsigned char>(peek())))
                    ++pos;
            } else if (!eof()) {
                ++pos;
            }
            auto nm = s.substr(st, pos - st);
            if (nm == "|") return "\xe2\x80\x96";          // \| → ‖
            if (nm == "{") return "{";
            if (nm == "}") return "}";
            if (auto it = symbolMap().find(nm); it != symbolMap().end())
                return std::string(it->second);
            return std::string(nm);
        }
        size_t st = pos;
        pos += cpLen();
        return std::string(s.substr(st, pos - st));
    }

    // A delimiter run at render scale `relD` (metrics at relD).
    BoxPtr delimBox(const std::string& glyph, float /*rel*/, float relD) {
        if (glyph.empty()) return spaceBox(0.0f, relD);
        return runBox(glyph, relD);
    }

    // Render scale so `glyph` spans `target` height (never shrinks).
    float sizeFor(const std::string& glyph, float rel, float target) {
        if (glyph.empty() || target <= 0.0f) return 1.0f;
        auto m = ctx.measureFace(glyph, ctx.baseScale * rel);
        if (m.height <= 0.0f) return 1.0f;
        return std::max(1.0f, target / m.height);
    }

    BoxPtr parseCommand(float rel) {
        ++pos;  // consume '\'
        // Command name: [a-zA-Z]+ or a single non-letter char.
        size_t start = pos;
        if (std::isalpha(static_cast<unsigned char>(peek()))) {
            while (std::isalpha(static_cast<unsigned char>(peek()))) ++pos;
        } else if (!eof()) {
            ++pos;
        }
        std::string_view name = s.substr(start, pos - start);

        if (name == "frac" || name == "dfrac" || name == "tfrac") {
            auto num = parseArg(rel);
            auto den = parseArg(rel);
            auto f = std::make_unique<FracBox>();
            float e = em(rel);
            f->thick = std::max(1.0f, 0.05f * e);
            float axis = 0.28f * e;      // math axis height above baseline
            float gap = 0.10f * e + f->thick;
            f->ruleY = -axis;
            f->numBase = -axis - gap - num->d;
            f->denBase = -axis + gap + den->h;
            f->num = std::move(num);
            f->den = std::move(den);
            f->w = std::max(f->num->w, f->den->w) + 0.2f * e;
            f->h = -f->numBase + f->num->h;
            f->d = f->denBase + f->den->d;
            return f;
        }
        if (name == "sqrt") {
            skipSpaces();
            if (peek() == '[') {  // \sqrt[n]{x} — skip the index
                while (!eof() && peek() != ']') ++pos;
                if (peek() == ']') ++pos;
            }
            auto inner = parseArg(rel);
            auto b = std::make_unique<SqrtBox>();
            b->face = ctx.mathFace;
            auto m = ctx.measureFace("√", ctx.baseScale * rel);
            b->sign = "√";
            b->rel = rel;
            b->signW = m.width + 0.10f * em(rel);
            b->thick = std::max(1.0f, 0.05f * em(rel));
            b->inner = std::move(inner);
            b->w = b->signW + b->inner->w;
            b->h = b->inner->h + 0.15f * em(rel) + b->thick;
            b->d = b->inner->d;
            return b;
        }
        if (name == "overline" || name == "overbar" || name == "underline") {
            auto inner = parseArg(rel);
            auto b = std::make_unique<RuledBox>();
            b->thick = std::max(1.0f, 0.05f * em(rel));
            bool over = (name != "underline");
            b->ruleOff = over ? -(inner->h + 0.10f * em(rel))
                              : (inner->d + 0.10f * em(rel));
            b->inner = std::move(inner);
            b->w = b->inner->w;
            b->h = over ? -b->ruleOff + b->thick : b->inner->h;
            b->d = over ? b->inner->d : b->ruleOff + b->thick;
            return b;
        }
        // Accents: \hat{x} → x + combining mark.
        if (auto it = accentMap().find(name); it != accentMap().end()) {
            auto inner = parseArg(rel);
            if (auto* rb = dynamic_cast<RunBox*>(inner.get());
                rb && !rb->text.empty()) {
                rb->text += it->second;
                auto m = ctx.measureFace(rb->text, ctx.baseScale * rel);
                rb->w = m.width; rb->h = m.ascent; rb->d = m.height - m.ascent;
                return inner;
            }
            auto h = std::make_unique<HBox>();
            h->kids.push_back(std::move(inner));
            h->kids.push_back(runBox(std::string(it->second), rel));
            finishHBox(*h);
            return h;
        }
        // \left … \right — auto-sized delimiters spanning the group.
        if (name == "left" || name == "right") {
            std::string glyph = readDelim();
            if (name == "right")  // stray \right: render plainly
                return delimBox(glyph, rel, rel);
            // Parse the enclosed group until the matching \right.
            // Nested \left…\right pairs are consumed recursively by
            // parseAtom, so a \right here always closes this group.
            auto h = std::make_unique<HBox>();
            while (!eof() && !atCmd("right")) {
                auto atom = parseAtom(rel);
                if (!atom) break;
                h->kids.push_back(std::move(atom));
            }
            finishHBox(*h);
            std::string rglyph;
            if (atCmd("right")) {
                pos += 6;  // consume "\right"
                rglyph = readDelim();
            }
            // Size each delimiter to span the content (10% margin).
            float target = (h->h + h->d) * 1.1f;
            auto l = delimBox(glyph, rel, rel * sizeFor(glyph, rel, target));
            auto r = delimBox(rglyph, rel, rel * sizeFor(rglyph, rel, target));
            auto out = std::make_unique<HBox>();
            out->kids.push_back(std::move(l));
            out->kids.push_back(std::move(h));
            out->kids.push_back(std::move(r));
            finishHBox(*out);
            return out;
        }
        // Explicit-size delimiters: \big \Big \bigg \Bigg (+l/r/m).
        {
            std::string_view base = name;
            if (base.size() > 1 &&
                (base.back() == 'l' || base.back() == 'r' ||
                 base.back() == 'm'))
                base = base.substr(0, base.size() - 1);
            float factor = base == "big"  ? 1.2f : base == "Big"  ? 1.8f
                         : base == "bigg" ? 2.4f : base == "Bigg" ? 3.0f
                                                                       : 0.0f;
            if (factor > 0.0f)
                return delimBox(readDelim(), rel, rel * factor);
        }
        // Font-variant groups: render contents plainly.
        if (name == "mathrm" || name == "mathbf" || name == "mathit" ||
            name == "mathsf" || name == "mathtt" || name == "mathcal" ||
            name == "mathbb" || name == "mathfrak" || name == "rm" ||
            name == "bf" || name == "it" || name == "sf" || name == "tt" ||
            name == "text" || name == "operatorname" || name == "boldsymbol" ||
            name == "mathdefault" || name == "mathregular") {
            return parseArg(rel);
        }
        // Spacing commands.
        if (auto it = spaceMap().find(name); it != spaceMap().end())
            return spaceBox(it->second, rel);
        // Symbol lookup.
        if (auto it = symbolMap().find(name); it != symbolMap().end()) {
            static const std::map<std::string_view, bool> bigOps = {
                {"sum", true}, {"prod", true}, {"coprod", true},
                {"bigcup", true}, {"bigcap", true}, {"bigoplus", true},
                {"bigotimes", true}, {"bigodot", true},
                {"biguplus", true}, {"bigsqcup", true},
                {"bigvee", true}, {"bigwedge", true},
                {"int", false}, {"iint", false}, {"iiint", false},
                {"oint", false},
            };
            if (auto bo = bigOps.find(name); bo != bigOps.end()) {
                // Display-style large operators render enlarged.
                auto b = std::make_unique<RunBox>();
                b->text = std::string(it->second);
                b->rel = rel * 1.25f;
                b->face = ctx.mathFace;
                b->bigOp = true;
                b->limits = bo->second;
                auto m = ctx.measureFace(b->text, ctx.baseScale * b->rel);
                b->w = m.width; b->h = m.ascent;
                b->d = m.height - m.ascent;
                return b;
            }
            return runBox(std::string(it->second), rel);
        }
        // Escaped chars / unknown commands render literally.
        if (name.size() == 1)
            return runBox(std::string(name), rel);
        return runBox("\\" + std::string(name), rel);
    }
};

} // namespace

// Lay out one segment (plain or math) into a box.
BoxPtr layoutSegment(std::string_view s, bool math, const Ctx& ctx) {
    if (!math) {
        Parser p{s, 0, ctx};
        return p.runBox(std::string(s), 1.0f);
    }
    Parser p{s, 0, ctx};
    auto h = std::make_unique<HBox>();
    while (!p.eof()) {
        auto atom = p.parseAtom(1.0f);
        if (!atom) break;
        h->kids.push_back(std::move(atom));
    }
    p.finishHBox(*h);
    return h;
}

} // namespace volcano::text
