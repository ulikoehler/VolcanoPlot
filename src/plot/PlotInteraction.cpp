// volcano/plot/PlotInteraction.cpp
#include "volcano/plot/Plot.hpp"
#include "volcano/plot/Interaction.hpp"
#include "volcano/plot/Rc.hpp"
#include "volcano/plot/Widgets.hpp"

#include <algorithm>
#include <cmath>
#include <set>
#include <utility>

namespace volcano::plot {

// ---------------------------------------------------------------- Interaction

std::vector<Axes*> Figure::allAxes() {
    std::vector<Axes*> out;
    for (auto& p : placements_) out.push_back(p.axes.get());
    for (auto& s : subfigs_)
        for (auto* ax : s.figure->allAxes()) out.push_back(ax);
    return out;
}

std::vector<const Axes*> Figure::allAxes() const {
    std::vector<const Axes*> out;
    for (auto& p : placements_) out.push_back(p.axes.get());
    for (auto& s : subfigs_)
        for (auto* ax : s.figure->allAxes()) out.push_back(ax);
    return out;
}

Axes* Figure::attachAxes(std::unique_ptr<Axes> ax) {
    Axes* raw = ax.get();
    raw->setFigure(this);
    AxesPlacement p;
    p.axes = std::move(ax);
    if (raw->subplotSpec()) {
        p.spec = *raw->subplotSpec();
        p.mode = PlacementMode::Grid;
    } else {
        p.mode = PlacementMode::FigureFraction;
        p.fx = 0.0f; p.fy = 0.0f; p.fw = 1.0f; p.fh = 1.0f;
    }
    placements_.push_back(std::move(p));
    markStale();
    return raw;
}

void Figure::setAxesFraction(Axes* ax, float l, float b, float w,
                             float h) {
    for (auto& p : placements_) {
        if (p.axes.get() != ax) continue;
        p.mode = PlacementMode::FigureFraction;
        p.fx = l; p.fy = b; p.fw = w; p.fh = h;
        p.spec = SubplotSpec{};
        ax->clearSubplotSpec();
        markStale();
        return;
    }
}

void Figure::setAxesSubplotSpec(Axes* ax, const SubplotSpec& spec) {
    for (auto& p : placements_) {
        if (p.axes.get() != ax) continue;
        p.mode = PlacementMode::Grid;
        p.spec = spec;
        ax->setSubplotSpec(spec);
        markStale();
        return;
    }
}

TextAnnotation& Figure::text(float x, float y, std::string s) {
    TextAnnotation t;
    t.x = x;
    t.y = y;
    t.coords = CoordSystem::Figure;
    t.text = std::move(s);
    figTexts_.push_back(std::move(t));
    markStale();
    return figTexts_.back();
}

void Figure::clear() {
    // mpl Figure.clear(): drop all axes, subfigures, figure artists,
    // legends and sup-labels; keep dpi/facecolor/style.
    placements_.clear();
    subfigs_.clear();
    retiredGrids_.clear();
    figTexts_.clear();
    figLegend_.visible = false;
    style_.title.text.clear();
    supXlabel_.clear();
    supYlabel_.clear();
    alignXLabels_ = alignYLabels_ = false;
    tightLayout_ = false;
    constrainedLayout_ = false;
    grid_ = std::make_shared<GridSpec>(1, 1);
    markStale();
}

std::unique_ptr<Axes> Figure::removeAxes(const Axes* ax) {
    for (auto it = placements_.begin(); it != placements_.end(); ++it) {
        if (it->axes.get() == ax) {
            auto owned = std::move(it->axes);
            placements_.erase(it);
            markStale();
            return owned;
        }
    }
    for (auto& s : subfigs_)
        if (auto owned = s.figure->removeAxes(ax)) return owned;
    return nullptr;
}

bool Figure::stale() const {
    if (stale_) return true;
    for (const auto* ax : allAxes())
        if (ax->stale()) return true;
    return false;
}

void Figure::setStale(bool v) {
    stale_ = v;
    for (auto* ax : allAxes()) ax->setStale(v);
}

Navigation& Figure::nav() {
    if (!nav_) nav_ = std::make_unique<Navigation>(*this);
    return *nav_;
}

Axes* Figure::axesAt(float x, float y) {
    // Topmost axes wins: later placements render on top.
    for (auto it = placements_.rbegin(); it != placements_.rend(); ++it) {
        auto& r = it->axes->rect;
        if (x >= r.x && x <= r.x + r.width &&
            y >= r.y && y <= r.y + r.height)
            return it->axes.get();
    }
    for (auto it = subfigs_.rbegin(); it != subfigs_.rend(); ++it)
        if (auto* ax = (*it).figure->axesAt(x, y)) return ax;
    return nullptr;
}

void Figure::dispatch(Event e) {
    // Fill hit-test fields for mouse-like events.
    if (e.type == Event::Type::ButtonPress ||
        e.type == Event::Type::ButtonRelease ||
        e.type == Event::Type::MotionNotify ||
        e.type == Event::Type::Scroll) {
        e.inaxes = axesAt(e.x, e.y);
        if (e.inaxes)
            e.dataPos = e.inaxes->fractionToData(
                e.inaxes->canvasToFraction({e.x, e.y}));
    }
    // Canvas subscribers first (mpl order), then legend dragging, then
    // widgets (topmost first — later widgets draw on top), then the
    // navigation controller.
    canvas_.emit(e);
    if (legendDragEvent(e)) return;
    if (artistDragEvent(e)) return;
    for (auto it = widgets_.rbegin(); it != widgets_.rend(); ++it)
        if ((*it)->handleEvent(e)) return;
    if (nav_) nav_->handleEvent(e);
}

bool Figure::legendDragEvent(const Event& e) {
    if (e.type == Event::Type::ButtonPress && e.button == 1) {
        // Topmost axes first (later placements render on top).
        auto tryAxes = [&](Axes* ax) -> bool {
            return ax && ax->style().legend.visible &&
                   ax->style().legend.draggable &&
                   ax->legendContains(e.x, e.y);
        };
        for (auto it = placements_.rbegin(); it != placements_.rend(); ++it)
            if (tryAxes(it->axes.get())) {
                legendDragAxes_ = it->axes.get();
                legendDragLast_ = {e.x, e.y};
                return true;
            }
        for (auto it = subfigs_.rbegin(); it != subfigs_.rend(); ++it)
            for (auto* ax : (*it).figure->allAxes())
                if (tryAxes(ax)) {
                    legendDragAxes_ = ax;
                    legendDragLast_ = {e.x, e.y};
                    return true;
                }
        return false;
    }
    if (!legendDragAxes_) return false;
    if (e.type == Event::Type::ButtonRelease && e.button == 1) {
        legendDragAxes_ = nullptr;
        return true;
    }
    if (e.type == Event::Type::MotionNotify) {
        auto& lg = legendDragAxes_->style().legend;
        lg.dragOffset.x += e.x - legendDragLast_.x;
        lg.dragOffset.y += e.y - legendDragLast_.y;
        legendDragLast_ = {e.x, e.y};
        return true;
    }
    return false;
}

bool Figure::artistDragEvent(const Event& e) {
    if (e.type == Event::Type::ButtonPress && e.button == 1) {
        auto hit = [](Rect2D r, float x, float y) {
            return r.width > 0 && x >= float(r.x) &&
                   x <= float(r.x) + float(r.width) && y >= float(r.y) &&
                   y <= float(r.y) + float(r.height);
        };
        // Topmost artist first: annotations then texts, both in reverse
        // draw order; axes in reverse placement order.
        auto tryAxes = [&](Axes* ax) -> Point2D* {
            if (!ax) return nullptr;
            for (auto it = ax->annotations().rbegin();
                 it != ax->annotations().rend(); ++it)
                if (it->draggable && !it->detached &&
                    hit(it->drawBox, e.x, e.y))
                    return &it->dragOffset;
            for (auto it = ax->texts().rbegin(); it != ax->texts().rend();
                 ++it)
                if (it->draggable && !it->detached &&
                    hit(it->drawBox, e.x, e.y))
                    return &it->dragOffset;
            return nullptr;
        };
        for (auto it = placements_.rbegin(); it != placements_.rend(); ++it)
            if (auto* off = tryAxes(it->axes.get())) {
                artistDrag_ = off;
                artistDragLast_ = {e.x, e.y};
                return true;
            }
        for (auto it = subfigs_.rbegin(); it != subfigs_.rend(); ++it)
            for (auto* ax : (*it).figure->allAxes())
                if (auto* off = tryAxes(ax)) {
                    artistDrag_ = off;
                    artistDragLast_ = {e.x, e.y};
                    return true;
                }
        return false;
    }
    if (!artistDrag_) return false;
    if (e.type == Event::Type::ButtonRelease && e.button == 1) {
        artistDrag_ = nullptr;
        return true;
    }
    if (e.type == Event::Type::MotionNotify) {
        artistDrag_->x += e.x - artistDragLast_.x;
        artistDrag_->y += e.y - artistDragLast_.y;
        artistDragLast_ = {e.x, e.y};
        return true;
    }
    return false;
}

TransformPtr Figure::transFigure() const {
    return plot::transFigure(*this);
}

} // namespace volcano::plot
