// src/text/MathTextInternal.hpp — internals shared by the
// MathText*.cpp translation units (split from MathText.cpp).
#pragma once

#include "volcano/text/MathText.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <map>
#include <memory>
#include <string>
#include <vector>

namespace volcano::text {

// ─── Symbol tables ─────────────────────────────────────────────────────────

inline const std::map<std::string_view, std::string_view>& symbolMap() {
    static const std::map<std::string_view, std::string_view> m = {
        // Greek lowercase
        {"alpha", "α"}, {"beta", "β"}, {"gamma", "γ"}, {"delta", "δ"},
        {"epsilon", "ϵ"}, {"varepsilon", "ε"}, {"zeta", "ζ"}, {"eta", "η"},
        {"theta", "θ"}, {"vartheta", "ϑ"}, {"iota", "ι"}, {"kappa", "κ"},
        {"lambda", "λ"}, {"mu", "μ"}, {"nu", "ν"}, {"xi", "ξ"},
        {"pi", "π"}, {"varpi", "ϖ"}, {"rho", "ρ"}, {"varrho", "ϱ"},
        {"sigma", "σ"}, {"varsigma", "ς"}, {"tau", "τ"}, {"upsilon", "υ"},
        {"phi", "ϕ"}, {"varphi", "φ"}, {"chi", "χ"}, {"psi", "ψ"},
        {"omega", "ω"},
        // Greek uppercase
        {"Gamma", "Γ"}, {"Delta", "Δ"}, {"Theta", "Θ"}, {"Lambda", "Λ"},
        {"Xi", "Ξ"}, {"Pi", "Π"}, {"Sigma", "Σ"}, {"Upsilon", "Υ"},
        {"Phi", "Φ"}, {"Psi", "Ψ"}, {"Omega", "Ω"},
        // Operators & relations
        {"times", "×"}, {"div", "÷"}, {"pm", "±"}, {"mp", "∓"},
        {"cdot", "⋅"}, {"cdots", "⋯"}, {"ldots", "…"}, {"dots", "…"},
        {"leq", "≤"}, {"le", "≤"}, {"geq", "≥"}, {"ge", "≥"},
        {"neq", "≠"}, {"ne", "≠"}, {"approx", "≈"}, {"simeq", "≃"},
        {"cong", "≅"}, {"equiv", "≡"}, {"sim", "∼"}, {"propto", "∝"},
        {"ll", "≪"}, {"gg", "≫"},
        // Sets & logic
        {"in", "∈"}, {"notin", "∉"}, {"ni", "∋"},
        {"subset", "⊂"}, {"supset", "⊃"}, {"subseteq", "⊆"},
        {"supseteq", "⊇"}, {"cup", "∪"}, {"cap", "∩"},
        {"setminus", "∖"}, {"emptyset", "∅"}, {"forall", "∀"},
        {"exists", "∃"}, {"nexists", "∄"}, {"neg", "¬"}, {"land", "∧"},
        {"wedge", "∧"}, {"lor", "∨"}, {"vee", "∨"},
        // Arrows
        {"rightarrow", "→"}, {"to", "→"}, {"leftarrow", "←"},
        {"gets", "←"}, {"Rightarrow", "⇒"}, {"Leftarrow", "⇐"},
        {"leftrightarrow", "↔"}, {"Leftrightarrow", "⇔"},
        {"mapsto", "↦"}, {"uparrow", "↑"}, {"downarrow", "↓"},
        // Big operators & misc
        {"sum", "∑"}, {"prod", "∏"}, {"coprod", "∐"}, {"int", "∫"},
        {"iint", "∬"}, {"iiint", "∭"}, {"oint", "∮"},
        {"bigcup", "⋃"}, {"bigcap", "⋂"}, {"bigoplus", "⨁"},
        {"bigotimes", "⨂"}, {"bigodot", "⨀"}, {"biguplus", "⨄"},
        {"bigsqcup", "⨆"}, {"bigvee", "⋁"}, {"bigwedge", "⋀"},
        {"partial", "∂"}, {"nabla", "∇"}, {"infty", "∞"},
        {"hbar", "ℏ"}, {"ell", "ℓ"}, {"Re", "ℜ"}, {"Im", "ℑ"},
        {"wp", "℘"}, {"aleph", "ℵ"}, {"imath", "ı"}, {"jmath", "ȷ"},
        {"degree", "°"}, {"circ", "∘"}, {"bullet", "•"},
        {"star", "⋆"}, {"ast", "∗"}, {"prime", "′"},
        {"oplus", "⊕"}, {"ominus", "⊖"}, {"otimes", "⊗"},
        {"oslash", "⊘"}, {"odot", "⊙"}, {"perp", "⊥"},
        {"parallel", "∥"}, {"angle", "∠"}, {"triangle", "△"},
        {"square", "□"}, {"blacksquare", "■"}, {"diamond", "⋄"},
        {"langle", "⟨"}, {"rangle", "⟩"}, {"lceil", "⌈"},
        {"rceil", "⌉"}, {"lfloor", "⌊"}, {"rfloor", "⌋"},
        {"lbrace", "{"}, {"rbrace", "}"}, {"lvert", "|"}, {"rvert", "|"},
        {"mid", "∣"}, {"top", "⊤"}, {"bot", "⊥"}, {"vdash", "⊢"},
        {"dashv", "⊣"}, {"models", "⊨"}, {"therefore", "∴"},
        {"because", "∵"}, {"%", "%"}, {"#", "#"}, {"&", "&"}, {"_", "_"},
    };
    return m;
}

// Combining accent marks (Unicode combining diacriticals).
inline const std::map<std::string_view, std::string_view>& accentMap() {
    static const std::map<std::string_view, std::string_view> m = {
        {"hat", "̂"}, {"widehat", "̂"},
        {"tilde", "̃"}, {"widetilde", "̃"},
        {"bar", "̄"}, {"dot", "̇"}, {"ddot", "̈"},
        {"vec", "⃗"}, {"breve", "̆"}, {"check", "̌"},
        {"acute", "́"}, {"grave", "̀"},
    };
    return m;
}

// Spacing commands → em widths.
inline const std::map<std::string_view, float>& spaceMap() {
    static const std::map<std::string_view, float> m = {
        {",", 3.0f/18.0f}, {":", 4.0f/18.0f}, {";", 5.0f/18.0f},
        {"!", -3.0f/18.0f}, {" ", 0.25f}, {"quad", 1.0f},
        {"qquad", 2.0f},
    };
    return m;
}


// ─── Box model ─────────────────────────────────────────────────────────────
//
// All box metrics (w/h/d) and stored offsets are absolute pixels, computed
// at parse time. `rel` is the font scale factor relative to baseScale —
// scripts measure runs at rel*0.7 etc.

struct Ctx {
    const MeasureFn& measure;
    const MeasureFn* measureAlt = nullptr;  // serif face (fontset)
    int mathFace = 0;      // face tag for runs emitted inside $...$
    float baseScale;
    TextMeasure measureFace(std::string_view s, float sc) const {
        if (mathFace == 1 && measureAlt) return (*measureAlt)(s, sc);
        return measure(s, sc);
    }
};

struct Box {
    float w = 0, h = 0, d = 0;  // width, height(above base), depth(below)
    virtual ~Box() = default;
    virtual void emit(MathLayout& out, float x, float baseline) const = 0;
};

using BoxPtr = std::unique_ptr<Box>;

struct SpaceBox : Box {
    void emit(MathLayout&, float, float) const override {}
};

struct RunBox : Box {
    std::string text;
    float rel = 1.0f;  // render scale relative to baseScale
    bool bigOp = false;    // large operator (\sum, \int, ...)
    bool limits = false;   // scripts stack above/below (not \int-family)
    int face = 0;          // fontset face (0 = primary, 1 = serif)
    void emit(MathLayout& out, float x, float baseline) const override {
        if (text.empty()) return;
        out.runs.push_back({text, x, baseline, rel, face});
    }
};

/// Large operator with limits stacked above/below (display style).
struct BigOpBox : Box {
    BoxPtr op, sup, sub;
    float supBase = 0, subBase = 0;  // baseline offsets (px)
    void emit(MathLayout& out, float x, float baseline) const override {
        float cx = x + w / 2.0f;
        op->emit(out, cx - op->w / 2.0f, baseline);
        if (sup) sup->emit(out, cx - sup->w / 2.0f, baseline + supBase);
        if (sub) sub->emit(out, cx - sub->w / 2.0f, baseline + subBase);
    }
};

struct HBox : Box {
    std::vector<BoxPtr> kids;
    void emit(MathLayout& out, float x, float baseline) const override {
        float cx = x;
        for (const auto& k : kids) {
            k->emit(out, cx, baseline);
            cx += k->w;
        }
    }
};

struct ScriptBox : Box {
    BoxPtr base, sup, sub;
    float supShift = 0, subShift = 0;  // baseline offsets (px)
    void emit(MathLayout& out, float x, float baseline) const override {
        base->emit(out, x, baseline);
        float sx = x + base->w;
        if (sup) sup->emit(out, sx, baseline + supShift);
        if (sub) sub->emit(out, sx, baseline + subShift);
    }
};

struct FracBox : Box {
    BoxPtr num, den;
    float ruleY = 0;                 // rule offset rel. to baseline (px, -up)
    float thick = 1.0f;
    float numBase = 0, denBase = 0;  // baseline offsets (px)
    void emit(MathLayout& out, float x, float baseline) const override {
        float cx = x + w / 2.0f;
        num->emit(out, cx - num->w / 2.0f, baseline + numBase);
        den->emit(out, cx - den->w / 2.0f, baseline + denBase);
        out.rules.push_back({x, baseline + ruleY, x + w, thick});
    }
};

struct SqrtBox : Box {
    BoxPtr inner;
    std::string sign;       // "√" run (empty for \overline)
    float rel = 1.0f;
    float signW = 0;
    float thick = 1.0f;
    int face = 0;
    void emit(MathLayout& out, float x, float baseline) const override {
        if (!sign.empty())
            out.runs.push_back({sign, x, baseline, rel, face});
        inner->emit(out, x + signW, baseline);
        // Overline rule above the radicand.
        out.rules.push_back({x + signW * 0.6f, baseline - h, x + w, thick});
    }
};

/// A box with a rule drawn above or below it (\overline, \underline).
struct RuledBox : Box {
    BoxPtr inner;
    float ruleOff = 0;   // rule y offset rel. to baseline (px)
    float thick = 1.0f;
    void emit(MathLayout& out, float x, float baseline) const override {
        inner->emit(out, x, baseline);
        out.rules.push_back({x, baseline + ruleOff, x + w, thick});
    }
};

// Lay out one segment (plain or math) into a box — defined in
// MathTextParse.cpp.
BoxPtr layoutSegment(std::string_view s, bool math, const Ctx& ctx);

} // namespace volcano::text
