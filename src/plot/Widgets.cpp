// volcano/plot/Widgets.cpp — interactive widget implementations
#include "volcano/plot/Widgets.hpp"
#include "volcano/plot/Axes.hpp"
#include "volcano/plot/Plot.hpp"
#include "WidgetsInternal.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <format>

namespace volcano::plot {

// ---------------------------------------------------------------- Slider
Slider::Slider(Rect2D r, std::string lbl, float vmin, float vmax,
               float vinit, int steps)
    : valstep(steps > 0 ? (vmax - vmin) / float(steps) : 0.0f),
      label(std::move(lbl)), valmin(vmin), valmax(vmax), val_(vinit) {
    rect = r;
}

float Slider::handleX() const {
    float f = (valmax > valmin) ? (val_ - valmin) / (valmax - valmin) : 0.0f;
    return rect.x + std::clamp(f, 0.0f, 1.0f) * rect.width;
}

void Slider::setFromX(float px) {
    float f = rect.width > 0 ? (px - rect.x) / rect.width : 0.0f;
    float v = valmin + std::clamp(f, 0.0f, 1.0f) * (valmax - valmin);
    if (valstep > 0) v = std::round(v / valstep) * valstep;
    setVal(std::clamp(v, valmin, valmax));
}

void Slider::setVal(float v) {
    if (v == val_) return;
    val_ = v;
    if (onChanged) onChanged(val_);
}

bool Slider::handleEvent(const Event& e) {
    if (!active) return false;
    if (isPress(e) && hitTest(e.x, e.y)) {
        dragging_ = true;
        setFromX(e.x);
        return true;
    }
    if (isMotion(e) && (e.buttons & 1) && dragging_) {
        setFromX(e.x);
        return true;
    }
    if (isRelease(e)) dragging_ = false;
    return false;
}

void Slider::draw(WidgetPainter& p) {
    if (!visible) return;
    p.fillRect(rect, kBg);
    p.outlineRect(rect, kFg);
    float cy = rect.y + rect.height * 0.5f;
    Point2D track[2] = {{float(rect.x) + 6, cy},
                        {float(rect.x + rect.width) - 6, cy}};
    p.line(track, kFg, 2.0f);
    float hx = std::clamp(handleX(), float(rect.x) + 6,
                          float(rect.x + rect.width) - 6);
    Point2D handle[2] = {{hx, float(rect.y) + 4},
                        {hx, float(rect.y + rect.height) - 4}};
    p.line(handle, kAccent, 3.0f);
    p.text(std::format("{} {:.3g}", label, val_), rect.x + 6, rect.y - 2, kFg, 0.7f);
}

// ---------------------------------------------------------------- RangeSlider
RangeSlider::RangeSlider(Rect2D r, std::string lbl, float vmin, float vmax,
                         float lo, float hi)
    : valmin(vmin), valmax(vmax), label(std::move(lbl)), lo_(lo), hi_(hi) {
    rect = r;
}

float RangeSlider::toX(float v) const {
    float f = (valmax > valmin) ? (v - valmin) / (valmax - valmin) : 0.0f;
    return rect.x + std::clamp(f, 0.0f, 1.0f) * rect.width;
}

void RangeSlider::setVal(float lo, float hi) {
    lo_ = std::clamp(lo, valmin, valmax);
    hi_ = std::clamp(hi, valmin, valmax);
    if (lo_ > hi_) std::swap(lo_, hi_);
    if (onChanged) onChanged(lo_, hi_);
}

void RangeSlider::setFromX(float px, int which) {
    float f = rect.width > 0 ? (px - rect.x) / rect.width : 0.0f;
    float v = valmin + std::clamp(f, 0.0f, 1.0f) * (valmax - valmin);
    if (which == 0) lo_ = std::min(v, hi_); else hi_ = std::max(v, lo_);
    if (onChanged) onChanged(lo_, hi_);
}

bool RangeSlider::handleEvent(const Event& e) {
    if (!active) return false;
    if (isPress(e) && hitTest(e.x, e.y)) {
        dragHandle_ = std::abs(e.x - toX(lo_)) < std::abs(e.x - toX(hi_)) ? 0 : 1;
        setFromX(e.x, dragHandle_);
        return true;
    }
    if (isMotion(e) && (e.buttons & 1) && dragHandle_ >= 0) {
        setFromX(e.x, dragHandle_);
        return true;
    }
    if (isRelease(e)) dragHandle_ = -1;
    return false;
}

void RangeSlider::draw(WidgetPainter& p) {
    if (!visible) return;
    p.fillRect(rect, kBg);
    p.outlineRect(rect, kFg);
    float cy = rect.y + rect.height * 0.5f;
    Point2D track[2] = {{float(rect.x) + 6, cy},
                        {float(rect.x + rect.width) - 6, cy}};
    p.line(track, kFg, 2.0f);
    float x0 = std::clamp(toX(lo_), float(rect.x) + 6,
                          float(rect.x + rect.width) - 6);
    float x1 = std::clamp(toX(hi_), float(rect.x) + 6,
                          float(rect.x + rect.width) - 6);
    Point2D span[2] = {{x0, cy}, {x1, cy}};
    p.line(span, kAccent, 4.0f);
    for (float hx : {x0, x1}) {
        Point2D h[2] = {{hx, float(rect.y) + 4},
                        {hx, float(rect.y + rect.height) - 4}};
        p.line(h, kAccent, 3.0f);
    }
    p.text(std::format("{} {:.3g}–{:.3g}", label, lo_, hi_),
           rect.x + 6, rect.y - 2, kFg, 0.7f);
}

// ---------------------------------------------------------------- Button
Button::Button(Rect2D r, std::string lbl) : label(std::move(lbl)) { rect = r; }

bool Button::handleEvent(const Event& e) {
    if (!active) return false;
    if (isPress(e) && hitTest(e.x, e.y)) { pressed_ = true; return true; }
    if (isRelease(e)) {
        bool was = pressed_;
        pressed_ = false;
        if (was && hitTest(e.x, e.y)) {
            if (onClick) onClick();
            return true;
        }
    }
    return false;
}

void Button::draw(WidgetPainter& p) {
    if (!visible) return;
    p.fillRect(rect, pressed_ ? kAccent : kBg);
    p.outlineRect(rect, kFg);
    auto m = p.measure(label, 0.8f);
    p.text(label, rect.x + (rect.width - m.width) * 0.5f,
           rect.y + (rect.height - m.height) * 0.5f + m.ascent * 0.5f,
           kFg, 0.8f);
}

// ---------------------------------------------------------------- CheckButtons
CheckButtons::CheckButtons(Rect2D r, std::vector<std::string> lbls,
                           std::vector<bool> checked)
    : labels(std::move(lbls)),
      checked_(std::move(checked)) {
    rect = r;
    checked_.resize(labels.size(), false);
}

float CheckButtons::rowH() const {
    return labels.empty() ? 0.0f : rect.height / float(labels.size());
}

bool CheckButtons::handleEvent(const Event& e) {
    if (!active || !isPress(e) || !hitTest(e.x, e.y)) return false;
    size_t i = size_t((e.y - rect.y) / rowH());
    if (i < labels.size()) {
        checked_[i] = !checked_[i];
        if (onChanged) onChanged(i, checked_[i]);
    }
    return true;
}

void CheckButtons::draw(WidgetPainter& p) {
    if (!visible) return;
    p.fillRect(rect, kBg);
    float rh = rowH();
    for (size_t i = 0; i < labels.size(); ++i) {
        float y = rect.y + float(i) * rh;
        Rect2D box{rect.x + 4, int32_t(y + rh * 0.5f - 5), 10, 10};
        p.outlineRect(box, kFg);
        if (checked_[i]) p.fillRect({box.x + 2, box.y + 2, box.width - 4, box.height - 4}, kAccent);
        p.text(labels[i], rect.x + 20, y + rh * 0.5f + 4, kFg, 0.7f);
    }
}

// ---------------------------------------------------------------- RadioButtons
RadioButtons::RadioButtons(Rect2D r, std::vector<std::string> lbls, int active)
    : labels(std::move(lbls)), active_(active) { rect = r; }

float RadioButtons::rowH() const {
    return labels.empty() ? 0.0f : rect.height / float(labels.size());
}

bool RadioButtons::handleEvent(const Event& e) {
    if (!active || !isPress(e) || !hitTest(e.x, e.y)) return false;
    size_t i = size_t((e.y - rect.y) / rowH());
    if (i < labels.size()) {
        active_ = int(i);
        if (onChanged) onChanged(i);
    }
    return true;
}

void RadioButtons::draw(WidgetPainter& p) {
    if (!visible) return;
    p.fillRect(rect, kBg);
    float rh = rowH();
    for (size_t i = 0; i < labels.size(); ++i) {
        float y = rect.y + float(i) * rh;
        Rect2D box{rect.x + 4, int32_t(y + rh * 0.5f - 5), 10, 10};
        p.outlineRect(box, kFg);
        if (int(i) == active_)
            p.fillRect({box.x + 2, box.y + 2, box.width - 4, box.height - 4}, kAccent);
        p.text(labels[i], rect.x + 20, y + rh * 0.5f + 4, kFg, 0.7f);
    }
}

// ---------------------------------------------------------------- TextBox
TextBox::TextBox(Rect2D r, std::string lbl, std::string initial)
    : label(std::move(lbl)), text_(std::move(initial)) { rect = r; }

bool TextBox::handleEvent(const Event& e) {
    if (!active) return false;
    if (isPress(e)) {
        focused_ = hitTest(e.x, e.y);
        return focused_;
    }
    if (!focused_) return false;
    if (e.type == Event::Type::KeyPress) {
        if (e.key == "\r" || e.key == "\n" || e.key == "Enter" ||
            e.key == "enter") {
            if (onSubmit) onSubmit(text_);
            return true;
        }
        if (e.key == "Escape" || e.key == "escape") {
            focused_ = false;
            return true;
        }
        if (e.key == "Backspace" || e.key == "backspace" ||
            e.key == "\x7f") {
            if (!text_.empty()) text_.pop_back();
            return true;
        }
        // Printable single characters (GLFW sends keycodes; test events use
        // single-char strings).
        if (e.key.size() == 1 && std::isprint(e.key[0])) {
            text_ += e.key[0];
            return true;
        }
    }
    return false;
}

void TextBox::draw(WidgetPainter& p) {
    if (!visible) return;
    p.fillRect(rect, kBg);
    p.outlineRect(rect, focused_ ? kAccent : kFg, focused_ ? 2.0f : 1.0f);
    p.text(label, rect.x + 4, rect.y + rect.height * 0.5f + 4, kFg, 0.7f);
    auto m = p.measure(label, 0.7f);
    p.text(text_, rect.x + 8 + m.width, rect.y + rect.height * 0.5f + 4,
           kFg, 0.7f);
}


} // namespace volcano::plot
