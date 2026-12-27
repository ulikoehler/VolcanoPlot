// volcano/render/VectorWritersEps.cpp — EPS canvas writer
// (split from VectorWriters.cpp).
#include "volcano/render/VectorWriters.hpp"
#include "volcano/encode/ImageEncoder.hpp"
#include "volcano/encode/MovieWriter.hpp"  // base64Encode

#ifdef VOLCANO_HAS_ZLIB
#include <zlib.h>
#endif

#include <cmath>
#include <format>
#include <cstdio>
#include <fstream>
#include <sstream>

#include "VectorWritersInternal.hpp"

namespace volcano::render {
namespace {

// ─── EPS ────────────────────────────────────────────────────────────────────

class EpsCanvas : public VectorCanvas {
public:
    EpsCanvas(float w, float h, VectorOptions o)
        : w_(w), h_(h), opts_(std::move(o)) {
        // Flip: work in y-down space to match the raster renderer.
        prologue_ = "0 " + num(h_) + " translate 1 -1 scale\n";
    }

    void polyline(std::span<const Point2D> pts, const Pen& pen) override {
        if (pts.size() < 2) return;
        setPen(pen);
        body_ += "newpath " + num(pts[0].x) + " " + num(pts[0].y) + " moveto\n";
        for (size_t i = 1; i < pts.size(); ++i)
            body_ += num(pts[i].x) + " " + num(pts[i].y) + " lineto\n";
        body_ += "stroke\n";
    }

    void polygon(std::span<const Point2D> pts, Color fill,
                 const Pen* stroke) override {
        if (pts.size() < 3) return;
        body_ += "gsave " + pdfColor(fill) + " setrgbcolor\nnewpath "
            + num(pts[0].x) + " " + num(pts[0].y) + " moveto\n";
        for (size_t i = 1; i < pts.size(); ++i)
            body_ += num(pts[i].x) + " " + num(pts[i].y) + " lineto\n";
        body_ += "closepath ";
        if (stroke) { body_ += "gsave fill grestore\n"; setPen(*stroke); body_ += "stroke\n"; }
        else body_ += "fill\n";
        body_ += "grestore\n";
    }

    void text(Point2D base, std::string_view utf8, float sizePx,
              Color color, float rot) override {
        if (utf8.empty()) return;
        // rot: radians CCW-positive (mpl). In the y-flipped user space
        // `rotate(deg)` turns CW visually — negate; the inner
        // `1 -1 scale` un-mirrors glyph shapes around the baseline.
        float deg = -rot * 180.0f / float(M_PI);
        body_ += "gsave /Helvetica findfont " + num(sizePx)
            + " scalefont setfont " + pdfColor(color) + " setrgbcolor\n"
            + num(base.x) + " " + num(base.y) + " translate "
            + num(deg) + " rotate 1 -1 scale\n0 0 moveto ("
            + psEscape(toLatin1(utf8)) + ") show\ngrestore\n";
    }

    void image(Rect2D r, uint32_t w, uint32_t h,
               std::span<const uint8_t> rgba) override {
        // Composite onto the figure facecolor (EPS has no alpha).
        const Color& bg = opts_.facecolor;
        body_ += "gsave\n" + num(float(r.x)) + " " + num(float(r.y))
            + " translate " + num(float(r.width)) + " " + num(float(r.height))
            + " scale\n" + std::to_string(w) + " " + std::to_string(h)
            + " 8 [" + std::to_string(w) + " 0 0 -" + std::to_string(h)
            + " 0 " + std::to_string(h)
            + "] {<currentfile> 3 string readhexstring pop} false 3 colorimage\n";
        int perLine = 0;
        for (size_t i = 0; i < size_t(w) * h; ++i) {
            char buf[8];
            float a = rgba[i * 4 + 3] / 255.0f;
            std::snprintf(buf, sizeof(buf), "%02x%02x%02x",
                int((rgba[i*4+0] * a + bg.r * (1 - a) * 255) + 0.5f),
                int((rgba[i*4+1] * a + bg.g * (1 - a) * 255) + 0.5f),
                int((rgba[i*4+2] * a + bg.b * (1 - a) * 255) + 0.5f));
            body_ += buf;
            if (++perLine == 12) { body_ += '\n'; perLine = 0; }
        }
        body_ += "\ngrestore\n";
    }

    void pushClip(Rect2D r) override {
        body_ += "gsave newpath " + num(float(r.x)) + " " + num(float(r.y))
            + " moveto " + num(float(r.width)) + " 0 rlineto 0 "
            + num(float(r.height)) + " rlineto " + num(-float(r.width))
            + " 0 rlineto closepath clip\n";
    }
    void popClip() override { body_ += "grestore\n"; }

    bool finish(const std::filesystem::path& path) override {
        std::string doc = "%!PS-Adobe-3.0 EPSF-3.0\n%%BoundingBox: 0 0 "
            + std::to_string(int(std::ceil(w_))) + " "
            + std::to_string(int(std::ceil(h_)))
            + "\n%%Creator: VolcanoPlot\n";
        for (auto& [k, v] : opts_.metadata)
            doc += "%%" + k + ": " + toLatin1(v) + "\n";
        doc += "%%EndComments\n" + prologue_;
        if (opts_.facecolor.a > 0)
            doc += pdfColor(opts_.facecolor) + " setrgbcolor\n0 0 " + num(w_)
                 + " " + num(h_) + " rectfill\n";
        doc += body_ + "showpage\n%%EOF\n";
        return writeFile(path, doc);
    }

private:
    void setPen(const Pen& p) {
        body_ += pdfColor(p.color) + " setrgbcolor " + num(p.width)
            + " setlinewidth\n";
        int cap = p.cap == plot::CapStyle::Round ? 1
                : p.cap == plot::CapStyle::Projecting ? 2 : 0;
        int join = p.join == plot::JoinStyle::Round ? 1
                 : p.join == plot::JoinStyle::Bevel ? 2 : 0;
        body_ += std::to_string(cap) + " setlinecap " + std::to_string(join)
            + " setlinejoin\n";
        if (!p.dashes.empty()) {
            body_ += "[";
            for (float d : p.dashes) body_ += num(d) + " ";
            body_ += "] " + num(p.dashOffset) + " setdash\n";
        } else body_ += "[] 0 setdash\n";
    }

    float w_, h_;
    VectorOptions opts_;
    std::string prologue_, body_;
};
} // namespace

std::unique_ptr<VectorCanvas>
makeEpsCanvas(float width, float height, const VectorOptions& opts) {
    return std::make_unique<EpsCanvas>(width, height, opts);
}

} // namespace volcano::render
