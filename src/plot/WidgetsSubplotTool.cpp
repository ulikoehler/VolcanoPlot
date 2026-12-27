// volcano/plot/WidgetsSubplotTool.cpp — subplot grid adjustment tool
#include "volcano/plot/Widgets.hpp"
#include "volcano/plot/Axes.hpp"
#include "volcano/plot/Plot.hpp"
#include "WidgetsInternal.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <format>

namespace volcano::plot {

// ---------------------------------------------------------------- SubplotTool
SubplotTool::SubplotTool(Figure* fig) : fig_(fig) {
    // Sliders are laid out in the widget rect when drawn/handled; here we
    // create one per parameter, values 0..1.
    for (const char* name : {"left", "bottom", "right", "top", "wspace", "hspace"}) {
        auto s = std::make_unique<Slider>(Rect2D{0, 0, 0, 0}, name, 0.0f, 1.0f, 0.0f);
        s->onChanged = [this](float) { apply(); };
        sliders_.push_back(std::move(s));
    }
}

void SubplotTool::apply() {
    if (!fig_) return;
    auto v = [&](size_t i) { return sliders_[i]->val(); };
    fig_->subplotsAdjust(v(0), v(1), v(2), v(3), v(4), v(5));
}

bool SubplotTool::handleEvent(const Event& e) {
    if (!active) return false;
    layoutSliders();
    for (auto& s : sliders_)
        if (s->handleEvent(e)) return true;
    return false;
}

void SubplotTool::draw(WidgetPainter& p) {
    if (!visible) return;
    layoutSliders();
    p.fillRect(rect, kBg);
    for (auto& s : sliders_) s->draw(p);
}

void SubplotTool::layoutSliders() {
    float n = float(sliders_.size());
    float h = n > 0 ? rect.height / n : rect.height;
    for (size_t i = 0; i < sliders_.size(); ++i)
        sliders_[i]->rect = {rect.x, rect.y + int32_t(float(i) * h),
                             rect.width, uint32_t(h - 4)};
}


} // namespace volcano::plot
