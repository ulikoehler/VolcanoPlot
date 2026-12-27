// volcano/render/MplCanvasReplay.cpp — op dispatch + replay helpers
// for MplCanvas. See MplCanvas.cpp / MplCanvas.hpp for the model.
#include "MplCanvasInternal.hpp"
#include "volcano/render/MplCanvas.hpp"
#include "VulkanGpuServices.hpp"

#include <volcano/backend/HeadlessBackend.hpp>
#ifdef VOLCANO_HAVE_SCREEN
#include <volcano/backend/ScreenBackend.hpp>
#endif
#include <volcano/plot/Collections.hpp>  // hatchTriangles
#include <volcano/plot/Stroke.hpp>
#include <volcano/text/MathText.hpp>

#include <algorithm>
#include <cmath>
#include <exception>
#include <variant>


namespace volcano::render {

// ═══ replay ═════════════════════════════════════════════════════════

void MplCanvas::execute(render::Cmd& cmd) {
    for (const auto& op : ops_)
        std::visit([&](const auto& o) {
            using T = std::decay_t<decltype(o)>;
            if constexpr (std::is_same_v<T, PathOp>) execPath(cmd, o);
            else if constexpr (std::is_same_v<T, ImageOp>) execImage(cmd, o);
            else if constexpr (std::is_same_v<T, TextOp>) execText(cmd, o);
            else if constexpr (std::is_same_v<T, TrisOp>) execTris(cmd, o);
            else if constexpr (std::is_same_v<T, InstanceOp>)
                execInstances(cmd, o);
            else if constexpr (std::is_same_v<T, PointsOp>)
                execPoints(cmd, o);
            else execGouraud(cmd, o);
        }, op);
}

plot::Path MplCanvas::pathFromOp(const PathOp& op) {
    // Rebuild the path. mpl may emit more codes than vertices (e.g.
    // QuadMesh paths where the CLOSEPOLY code has no vertex): iterate
    // over the codes and synthesize the closing vertex from the
    // current subpath start so `toPolylines` still marks it closed.
    plot::Path p;
    size_t nv = op.verts.size() / 2;
    p.vertices.reserve(std::max(nv, op.codes.size()));
    p.codes.reserve(std::max(nv, op.codes.size()));
    size_t subStart = 0;
    for (size_t i = 0; i < op.codes.size(); ++i) {
        auto code = static_cast<plot::Path::Code>(op.codes[i]);
        plot::Point2D pt;
        if (i < nv) {
            pt = {op.verts[2 * i], op.verts[2 * i + 1]};
        } else if (code == plot::Path::ClosePoly &&
                   !p.vertices.empty()) {
            pt = p.vertices[subStart];
        } else {
            break;
        }
        if (code == plot::Path::MoveTo) subStart = p.vertices.size();
        p.vertices.push_back(pt);
        p.codes.push_back(code);
    }
    // Vertices without codes become implicit LINETO segments.
    for (size_t i = p.vertices.size(); i < nv; ++i) {
        p.vertices.push_back({op.verts[2 * i], op.verts[2 * i + 1]});
        p.codes.push_back(p.codes.empty() ? plot::Path::MoveTo
                                          : plot::Path::LineTo);
    }
    return p;
}

void MplCanvas::gpuPrepass() {
    if (!gpuLine_->inited()) return;
    auto pre = backend_->gpu().beginPrePass();
    render::Cmd& pcb = *pre;
    bool recorded = false;
    gpuLine_->resetScratch();
    for (auto& v : ops_) {
        auto* op = std::get_if<PathOp>(&v);
        if (!op || op->edge.a <= 0.0f || op->lwPx <= 0.0f ||
            !op->dashSeq.empty() || !op->clipRing.empty())
            continue;
        op->subsCache = pathFromOp(*op).toPolylines();
        size_t total = 0;
        bool anyClosed = false;
        for (auto& sp : op->subsCache) {
            anyClosed |= sp.closed;
            total += sp.points.size();
        }
        if (anyClosed) {
            op->subsCache.clear();
            continue;
        }
        // Massively oversampled polylines: replay strokes the per-
        // pixel-column min/max envelope instead — raster-equivalent
        // coverage at ~2 verts per column.
        auto ext = backend_->extent();
        float clipW = op->clip ? float(op->clip->width)
                               : float(ext.width);
        size_t huge = size_t(std::max(8192.0f, clipW * 4.0f));
        if (total > huge) {
            op->decimateEdge = true;
            continue;
        }
        // CPU stroking wins for small paths (dispatch overhead).
        if (total < 1024) {
            op->subsCache.clear();
            continue;
        }
        plot::StrokeParams sp;
        sp.width = op->lwPx;
        sp.join = op->join;
        sp.cap = op->cap;
        for (auto& sub : op->subsCache) {
            if (sub.points.size() < 2) continue;
            auto ms = gpuLine_->tessellate(pcb, sub.points,
                                          sp, op->edge);
            op->edgeMeshes.insert(op->edgeMeshes.end(), ms.begin(),
                                  ms.end());
        }
        op->gpuStroke = true;
        recorded = true;
    }
    if (recorded)
        backend_->gpu().submitPrePass(std::move(pre));
    // (if nothing was recorded the prepass cmd is simply dropped)
}

void MplCanvas::execImage(render::Cmd& cmd, const ImageOp& op) {
    if (op.w == 0 || op.h == 0 || op.rgba.size() < size_t(op.w) * op.h * 4)
        return;
    plot::Grid2D g;
    g.width = op.w; g.height = op.h;
    g.rgba.resize(size_t(op.w) * op.h);
    for (size_t i = 0; i < g.rgba.size(); ++i) {
        uint32_t r = op.rgba[4 * i], gg = op.rgba[4 * i + 1];
        uint32_t b = op.rgba[4 * i + 2], a = op.rgba[4 * i + 3];
        g.rgba[i] = r | (gg << 8) | (b << 16) | (a << 24);
    }
    g.xRange = {0, 1}; g.yRange = {0, 1};
    plot::Colormap cmap;  // unused in rgba mode
    heat_->upload(g, cmap);
    // The grid rect maps onto the dst pixel rect; clip to dst ∩ op.clip.
    plot::Rect2D sc = op.dst;
    if (op.clip) {
        int x0 = std::max(op.dst.x, op.clip->x);
        int y0 = std::max(op.dst.y, op.clip->y);
        int x1 = std::min(op.dst.x + int(op.dst.width),
                          op.clip->x + int(op.clip->width));
        int y1 = std::min(op.dst.y + int(op.dst.height),
                          op.clip->y + int(op.clip->height));
        sc = {x0, y0, uint32_t(std::max(0, x1 - x0)),
              uint32_t(std::max(0, y1 - y0))};
    }
    if (sc.width == 0 || sc.height == 0) return;
    plot::Transform2D t{};
    t.view.x = {0, 1}; t.view.y = {0, 1};
    heat_->draw(cmd, (sc), t);
}

void MplCanvas::execGouraud(render::Cmd& cmd, const GouraudOp& op) {
    plot::Point2D tri[3] = {{op.x[0], op.y[0]}, {op.x[1], op.y[1]},
                            {op.x[2], op.y[2]}};
    auto res = backend_->extent();
    spine_->drawTrianglesVC(cmd, clipOr(op.clip, res), res,
                           std::span{tri, 3}, std::span{op.c, 3});
}

void MplCanvas::execTris(render::Cmd& cmd, const TrisOp& op) {
    size_t n = op.verts.size() / 2;
    if (n < 3 || op.colors.size() < n * 4) return;
    trisScratch_.resize(n);
    for (size_t i = 0; i < n; ++i)
        trisScratch_[i] = {op.verts[2 * i], op.verts[2 * i + 1]};
    auto res = backend_->extent();
    spine_->drawTrianglesVC(
        cmd, clipOr(op.clip, res), res, trisScratch_,
        std::span{reinterpret_cast<const plot::Color*>(op.colors.data()),
                  n});
}

void MplCanvas::execPoints(render::Cmd& cmd, const PointsOp& op) {
    size_t n = op.xy.size() / 2;
    if (!n || op.sizes.empty()) return;
    auto* pts = reinterpret_cast<const plot::Point2D*>(op.xy.data());
    std::span<const plot::Point2D> pspan{pts, n};

    std::span<const plot::Color> cols;
    std::vector<plot::Color> colScratch;
    if (op.rgba.size() >= n * 4) {
        cols = {reinterpret_cast<const plot::Color*>(op.rgba.data()), n};
    } else {
        colScratch.assign(n, op.uniform);
        cols = colScratch;
    }
    std::vector<float> szScratch;
    std::span<const float> sz = op.sizes;
    if (sz.size() == 1 && n > 1) {
        szScratch.assign(n, sz[0]);
        sz = szScratch;
    } else if (sz.size() < n) {
        szScratch.resize(n);
        for (size_t i = 0; i < n; ++i) szScratch[i] = sz[i % sz.size()];
        sz = szScratch;
    }

    if (!pointInit_) {
        pointR_->upload(pspan, cols, sz);
        pointInit_ = true;
    } else {
        pointR_->updatePoints(pspan, cols, sz);
    }

    // Canvas-pixel view: x spans [0,W]; y is given the reversed range
    // [H,0] so canvas Y-down coords land correctly after the shader's
    // Y-flip (viewMin=H, span=-H).
    auto res = backend_->extent();
    plot::Transform2D t;
    t.view.x = {0.0f, static_cast<float>(res.width)};
    t.view.y = {static_cast<float>(res.height), 0.0f};
    primitives::MarkerParams m;
    m.code = op.code; m.fill = op.fill;
    m.numsides = op.sides; m.angle = op.angle;
    plot::Rect2D vp{0, 0, res.width, res.height};
    pointR_->draw(cmd, vp, clipOr(op.clip, res), t,
                 static_cast<uint32_t>(n), m);
}

} // namespace volcano::render
