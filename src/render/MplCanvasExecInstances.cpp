// volcano/render/MplCanvasExecInstances.cpp — InstanceOp replay
// for MplCanvas. See MplCanvas.cpp for the model.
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

void MplCanvas::execInstances(render::Cmd& cmd,
                              const InstanceOp& op) {
    auto res = backend_->extent();
    auto clip = clipOr(op.clip, res);
    size_t n = op.instXY.size() / 2;
    if (n == 0) return;
    bool perInstFace = op.instRGBA.size() >= n * 4;
    bool perInstEdge = op.edgeRGBA.size() >= n * 4;

    // Rebuild the template path (orphan CLOSEPOLY tolerated, as in
    // execPath), then split into subpaths.
    plot::Path p;
    size_t nv = op.tplVerts.size() / 2;
    p.vertices.reserve(std::max(nv, op.tplCodes.size()));
    p.codes.reserve(std::max(nv, op.tplCodes.size()));
    size_t subStart = 0;
    for (size_t i = 0; i < op.tplCodes.size(); ++i) {
        auto code = static_cast<plot::Path::Code>(op.tplCodes[i]);
        plot::Point2D pt;
        if (i < nv) {
            pt = {op.tplVerts[2 * i], op.tplVerts[2 * i + 1]};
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
    for (size_t i = p.vertices.size(); i < nv; ++i) {
        p.vertices.push_back({op.tplVerts[2 * i], op.tplVerts[2 * i + 1]});
        p.codes.push_back(p.codes.empty() ? plot::Path::MoveTo
                                          : plot::Path::LineTo);
    }
    // Templates are already in pixel units (marker size is baked into
    // the verts and instance scale is 1). Tessellating every curve at
    // the default 16 steps gives ~130 verts for a 3px marker — pure
    // waste of rasterizer throughput. Scale the subdivision count to
    // the template's on-screen extent (~1px chords).
    float tplMax = 1.0f;
    for (auto& v : p.vertices) {
        tplMax = std::max(tplMax, std::max(std::abs(v.x), std::abs(v.y)));
    }
    int curveSteps = tplMax <= 3.0f
        ? 1
        : std::clamp(int(std::lround(tplMax / 1.5f)), 2, 16);
    auto subs = p.toPolylines(curveSteps);

    bool perInstScale = op.instScale.size() >= n * 2;
    auto fillInsts = [&](std::span<const float> rgba,
                         plot::Color uniform) {
        instScratch_.resize(n);
        for (size_t i = 0; i < n; ++i) {
            auto& pi = instScratch_[i];
            pi.ox = op.instXY[2 * i];
            pi.oy = op.instXY[2 * i + 1];
            if (perInstScale) {
                pi.sx = op.instScale[2 * i];
                pi.sy = op.instScale[2 * i + 1];
            } else {
                pi.sx = 1.0f; pi.sy = 1.0f;
            }
            if (!rgba.empty()) {
                pi.r = rgba[4 * i];     pi.g = rgba[4 * i + 1];
                pi.b = rgba[4 * i + 2]; pi.a = rgba[4 * i + 3];
            } else {
                pi.r = uniform.r; pi.g = uniform.g;
                pi.b = uniform.b; pi.a = uniform.a;
            }
        }
        return std::span<const primitives::PathInstance>(instScratch_);
    };

    // ── fill: ear-clip each closed subpath, then ONE instanced draw ──
    bool wantFill = perInstFace
        ? ([&] { for (size_t i = 0; i < n; ++i)
                     if (op.instRGBA[4 * i + 3] > 0) return true;
                 return false; }())
        : op.uniform.a > 0.0f;
    if (wantFill) {
        tplScratch_.clear();
        for (auto& sp : subs) {
            if (!sp.closed || sp.points.size() < 3) continue;
            auto pts = sp.points;
            if (pts.size() >= 4 && pts.front().x == pts.back().x &&
                pts.front().y == pts.back().y)
                pts.pop_back();
            if (pts.size() < 3) continue;
            auto t = earClip(pts);
            tplScratch_.insert(tplScratch_.end(), t.begin(), t.end());
        }
        if (!tplScratch_.empty()) {
                    instFill_->setTemplate(tplScratch_);
            instFill_->drawInstanced(
                cmd, clip, res,
                fillInsts(op.instRGBA, op.uniform));
        }
    }

    // ── edge: stroke template, then ONE instanced draw ──
    bool anyEdge = perInstEdge
        ? ([&] { for (size_t i = 0; i < n; ++i)
                     if (op.edgeRGBA[4 * i + 3] > 0) return true;
                 return false; }())
        : op.uniformEdge.a > 0.0f;
    if (anyEdge && op.lwPx > 0.0f) {
        plot::StrokeParams sp;
        sp.width = op.lwPx;
        sp.join = op.join;
        sp.cap = op.cap;
        tplScratch_.clear();
        for (auto& sub : subs) {
            if (sub.points.size() < 2) continue;
            auto pts = sub.points;
            if (sub.closed &&
                (pts.front().x != pts.back().x ||
                 pts.front().y != pts.back().y))
                pts.push_back(pts.front());
            auto mesh = plot::strokePolyline(pts, sp);
            tplScratch_.insert(tplScratch_.end(), mesh.verts.begin(),
                               mesh.verts.end());
        }
        if (!tplScratch_.empty()) {
                    instEdge_->setTemplate(tplScratch_);
            instEdge_->drawInstanced(
                cmd, clip, res,
                fillInsts(op.edgeRGBA, op.uniformEdge));
        }
    }
}

} // namespace volcano::render
