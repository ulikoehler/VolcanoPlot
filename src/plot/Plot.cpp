// volcano/plot/Plot.cpp
#include "volcano/plot/Plot.hpp"
#include "volcano/plot/Interaction.hpp"
#include "volcano/plot/Rc.hpp"
#include "volcano/plot/Widgets.hpp"

#include <algorithm>
#include <cmath>
#include <set>
#include <utility>

namespace volcano::plot {

void IPlot::contributeToAutoscaleGpu(
    [[maybe_unused]] render::primitives::ReduceRenderer& reducer,
    Viewport& v) const {
    // Default: fall back to the CPU autoscale contribution.
    contributeToAutoscale(v);
}

std::pair<bool, bool> IPlot::feedsData(const Axes& axes) const {
    if (!transform) return {true, true};
    // Blended transforms feed each axis independently (mpl
    // blended_transform_factory: x/y_transform may contain transData).
    if (const Transform* xb = transform->xBranch()) {
        const Transform* yb = transform->yBranch();
        return {xb->containsDataBranch(axes),
                yb ? yb->containsDataBranch(axes) : false};
    }
    bool d = transform->containsDataBranch(axes);
    return {d, d};
}

Figure::~Figure() = default;

void Figure::autofmtXDate(float bottom, float rotation,
                          std::string_view halign,
                          std::string_view which) {
    (void)which;
    auto axes = allAxes();
    bool allSubplots = !axes.empty();
    for (const auto* ax : axes)
        if (!ax->subplotSpec()) allSubplots = false;

    auto styleLabels = [rotation, halign](Axes& ax) {
        auto& font = ax.style().xAxis.tickFont;
        font.rotation = rotation * float(M_PI) / 180.0f;
        if (halign == "right") font.halign = HAlign::Right;
        else if (halign == "center") font.halign = HAlign::Center;
        else if (halign == "left") font.halign = HAlign::Left;
    };

    if (axes.size() == 1) {
        styleLabels(*axes.front());
    } else if (allSubplots) {
        for (auto* ax : axes) {
            const auto& spec = *ax->subplotSpec();
            const bool lastRow = spec.grid &&
                spec.row + spec.rowSpan >= spec.grid->rows();
            if (lastRow) {
                styleLabels(*ax);
            } else {
                ax->setXTickLabelsVisible(false, false);
                ax->style().xAxis.label.clear();
            }
        }
    }
    if (allSubplots) grid_->bottom = bottom;
    markStale();
}

namespace {
/// mpl: the top-level GridSpec is built from the figure.subplot.* rc
/// params of the style in effect at Figure construction.
void applySubplotGrid(GridSpec& g, const FigureStyle& s) {
    g.left = s.subplotLeft;
    g.right = s.subplotRight;
    g.bottom = s.subplotBottom;
    g.top = s.subplotTop;
    g.wspace = s.subplotWspace;
    g.hspace = s.subplotHspace;
}
} // namespace

Figure::Figure() : grid_(std::make_shared<GridSpec>(1, 1)), style_(rc::params()) {
    applySubplotGrid(*grid_, style_);
}

Figure::Figure(uint32_t rows, uint32_t cols)
    : grid_(std::make_shared<GridSpec>(rows, cols)), style_(rc::params()) {
    applySubplotGrid(*grid_, style_);
}

Figure::Figure(std::shared_ptr<GridSpec> grid)
    : grid_(std::move(grid)), style_(rc::params()) {}

Axes* Figure::addAxes(uint32_t row, uint32_t col, uint32_t rowSpan, uint32_t colSpan) {
    return addAxes(grid_->at(row, col, rowSpan, colSpan));
}

Axes* Figure::addAxes(const SubplotSpec& spec) {
    auto a = std::make_unique<Axes>();
    Axes* raw = a.get();
    raw->setFigure(this);
    raw->setSubplotSpec(spec);
    AxesPlacement p;
    p.axes = std::move(a);
    p.spec = spec;
    p.mode = PlacementMode::Grid;
    placements_.push_back(std::move(p));
    markStale();
    return raw;
}

Axes* Figure::addAxesFraction(float l, float b, float w, float h) {
    auto a = std::make_unique<Axes>();
    Axes* raw = a.get();
    raw->setFigure(this);
    AxesPlacement p;
    p.axes = std::move(a);
    p.mode = PlacementMode::FigureFraction;
    // matplotlib uses figure fraction with origin at bottom-left; the
    // framebuffer is top-left origin so convert y.
    p.fx = l; p.fy = b; p.fw = w; p.fh = h;
    placements_.push_back(std::move(p));
    markStale();
    return raw;
}

Axes* Figure::subplot2grid(std::pair<uint32_t, uint32_t> shape,
                           std::pair<uint32_t, uint32_t> loc,
                           uint32_t rowSpan, uint32_t colSpan) {
    if (grid_->rows() != shape.first || grid_->cols() != shape.second) {
        retiredGrids_.push_back(grid_);
        grid_ = std::make_shared<GridSpec>(shape.first, shape.second);
    }
    return addAxes(loc.first, loc.second, rowSpan, colSpan);
}

std::map<std::string, Axes*>
Figure::subplotMosaic(const std::vector<std::vector<std::string>>& layout) {
    if (layout.empty()) return {};
    uint32_t rows = static_cast<uint32_t>(layout.size());
    uint32_t cols = 0;
    for (const auto& row : layout)
        cols = std::max(cols, static_cast<uint32_t>(row.size()));
    retiredGrids_.push_back(grid_);
    grid_ = std::make_shared<GridSpec>(rows, cols);

    // Find the bounding box of each label.
    struct Ext { uint32_t r0 = ~0u, r1 = 0, c0 = ~0u, c1 = 0; };
    std::map<std::string, Ext> boxes;
    std::vector<std::string> order;
    for (uint32_t r = 0; r < rows; ++r) {
        for (uint32_t c = 0; c < layout[r].size(); ++c) {
            const auto& label = layout[r][c];
            if (label.empty() || label == ".") continue;
            auto& e = boxes[label];
            if (e.r0 == ~0u) order.push_back(label);
            e.r0 = std::min(e.r0, r); e.r1 = std::max(e.r1, r);
            e.c0 = std::min(e.c0, c); e.c1 = std::max(e.c1, c);
        }
    }
    std::map<std::string, Axes*> out;
    for (const auto& label : order) {
        const auto& e = boxes[label];
        out[label] = addAxes(e.r0, e.c0, e.r1 - e.r0 + 1, e.c1 - e.c0 + 1);
    }
    return out;
}

Figure* Figure::addSubfigure(const SubplotSpec& spec,
                             uint32_t rows, uint32_t cols) {
    auto f = std::make_unique<Figure>(rows, cols);
    Figure* raw = f.get();
    subfigs_.push_back({std::move(f), spec});
    return raw;
}

std::vector<Figure*> Figure::subfigures(uint32_t rows, uint32_t cols) {
    retiredGrids_.push_back(grid_);
    grid_ = std::make_shared<GridSpec>(rows, cols);
    std::vector<Figure*> out;
    for (uint32_t r = 0; r < rows; ++r)
        for (uint32_t c = 0; c < cols; ++c)
            out.push_back(addSubfigure(grid_->at(r, c)));
    return out;
}

Axes* Figure::twinx(Axes& parent) {
    auto a = std::make_unique<Axes>();
    Axes* raw = a.get();
    raw->setFigure(this);
    // The twin adopts the parent's x range (parent.shareX copies its
    // range + manual flag into the twin).
    parent.shareX(*raw);
    raw->setYTicksRight(true);
    // matplotlib twin axes have an invisible patch so the parent's
    // artists stay visible underneath the overlay.
    raw->style().axesFaceColor = Color::transparent();
    AxesPlacement p;
    p.axes = std::move(a);
    p.mode = PlacementMode::Overlay;
    p.relTo = &parent;
    placements_.push_back(std::move(p));
    return raw;
}

Axes* Figure::twiny(Axes& parent) {
    auto a = std::make_unique<Axes>();
    Axes* raw = a.get();
    raw->setFigure(this);
    parent.shareY(*raw);
    raw->setXTicksTop(true);
    raw->style().axesFaceColor = Color::transparent();
    AxesPlacement p;
    p.axes = std::move(a);
    p.mode = PlacementMode::Overlay;
    p.relTo = &parent;
    placements_.push_back(std::move(p));
    return raw;
}

Axes* Figure::insetAxes(Axes& parent, float x, float y, float w, float h) {
    auto a = std::make_unique<Axes>();
    Axes* raw = a.get();
    raw->setFigure(this);
    AxesPlacement p;
    p.axes = std::move(a);
    p.mode = PlacementMode::Inset;
    p.relTo = &parent;
    p.fx = x; p.fy = y; p.fw = w; p.fh = h;
    placements_.push_back(std::move(p));
    return raw;
}

Axes* Figure::appendAxes(Axes& parent, Side side, float size, float pad) {
    auto a = std::make_unique<Axes>();
    Axes* raw = a.get();
    raw->setFigure(this);
    AxesPlacement p;
    p.axes = std::move(a);
    p.mode = PlacementMode::Located;
    p.relTo = &parent;
    p.side = side;
    p.locatedSize = size;
    p.locatedPad = pad;
    placements_.push_back(std::move(p));
    return raw;
}

void Figure::subplotsAdjust(float left, float bottom, float right, float top,
                            float wspace, float hspace) {
    grid_->left = left;
    grid_->bottom = bottom;
    grid_->right = right;
    grid_->top = top;
    grid_->wspace = wspace;
    grid_->hspace = hspace;
    markStale();
}

void Figure::syncSharedAxes() {
    // Iteratively propagate shared ranges until stable (handles chains).
    // When exactly one side of a share pair has manual limits, those win;
    // otherwise the union is used (like matplotlib's shared autoscale).
    auto syncRange = [](Axes& a, Axes& b, Range Viewport::* axis,
                        bool aManual, bool bManual) {
        Range& ra = a.viewport().*axis;
        Range& rb = b.viewport().*axis;
        if (ra.min == rb.min && ra.max == rb.max) return false;
        if (aManual && !bManual)      rb = ra;
        else if (bManual && !aManual) ra = rb;
        else {
            Range u{std::min(ra.min, rb.min), std::max(ra.max, rb.max)};
            ra = u; rb = u;
        }
        return true;
    };
    for (int iter = 0; iter < 4; ++iter) {
        bool changed = false;
        for (auto& p : placements_) {
            for (Axes* other : p.axes->sharedX())
                changed |= syncRange(*p.axes, *other, &Viewport::x,
                                     p.axes->manualX(), other->manualX());
            for (Axes* other : p.axes->sharedY())
                changed |= syncRange(*p.axes, *other, &Viewport::y,
                                     p.axes->manualY(), other->manualY());
            for (Axes* other : p.axes->sharedZ())
                changed |= syncRange(*p.axes, *other, &Viewport::z,
                                     p.axes->manualZ(), other->manualZ());
        }
        if (!changed) break;
    }
}

} // namespace volcano::plot
