// volcano/render/VectorWritersPgf.cpp — PGF canvas writer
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

// ─── PGF ────────────────────────────────────────────────────────────────────

class PgfCanvas : public VectorCanvas {
public:
    PgfCanvas(float w, float h, VectorOptions o)
        : w_(w), h_(h), opts_(std::move(o)) {}

    void polyline(std::span<const Point2D> pts, const Pen& pen) override {
        if (pts.size() < 2) return;
        setPen(pen);
        body_ += "\\pgfpathmoveto{" + pt(pts[0]) + "}\n";
        for (size_t i = 1; i < pts.size(); ++i)
            body_ += "\\pgfpathlineto{" + pt(pts[i]) + "}\n";
        body_ += "\\pgfusepath{stroke}\n";
    }

    void polygon(std::span<const Point2D> pts, Color fill,
                 const Pen* stroke) override {
        if (pts.size() < 3) return;
        body_ += colorCmd(fill, "fill") + "\\pgfpathmoveto{" + pt(pts[0]) + "}\n";
        for (size_t i = 1; i < pts.size(); ++i)
            body_ += "\\pgfpathlineto{" + pt(pts[i]) + "}\n";
        body_ += "\\pgfpathclose\n";
        if (stroke) { setPen(*stroke); body_ += "\\pgfusepath{fill,stroke}\n"; }
        else body_ += "\\pgfusepath{fill}\n";
    }

    void text(Point2D base, std::string_view utf8, float sizePx,
              Color color, float rot) override {
        if (utf8.empty()) return;
        // rot: radians CCW-positive (mpl); pgf rotate is CCW in its
        // y-up frame — the same visual direction, no negation.
        body_ += colorCmd(color, "text")
            + "\\pgftext[base,left,at={\\pgfpoint{" + num(base.x * kPt)
            + "pt}{" + num((h_ - base.y) * kPt) + "pt}}";
        if (rot != 0.0f) body_ += ",rotate=" + num(rot * 180.0f / float(M_PI));
        body_ += "]{\\fontsize{" + num(sizePx * kPt) + "}{"
            + num(sizePx * kPt * 1.2f) + "}\\selectfont "
            + pgfEscape(utf8) + "}\n";
    }

    void image(Rect2D r, uint32_t w, uint32_t h,
               std::span<const uint8_t> rgba) override {
        pendingImages_.push_back({r, w, h,
                                  {rgba.begin(), rgba.end()}});
    }

    void pushClip(Rect2D r) override {
        body_ += "\\begin{pgfscope}\\pgfpathrectangle{\\pgfpoint{"
            + num(float(r.x) * kPt) + "pt}{" + num((h_ - r.y - r.height) * kPt)
            + "pt}}{\\pgfpoint{" + num(float(r.width) * kPt) + "pt}{"
            + num(float(r.height) * kPt) + "pt}}\n"
            + "\\pgfusepath{clip}\n";
    }
    void popClip() override { body_ += "\\end{pgfscope}\n"; }

    bool finish(const std::filesystem::path& path) override {
        std::string base = path.stem().string();
        std::string doc = "\\begingroup\n";
        for (auto& [k, v] : opts_.metadata)
            doc += "%% " + k + ": " + v + "\n";
        if (opts_.facecolor.a > 0)
            doc += colorCmd(opts_.facecolor, "fill")
                + "\\pgfpathrectangle{\\pgfpoint{0pt}{0pt}}{\\pgfpoint{"
                + num(w_ * kPt) + "pt}{" + num(h_ * kPt) + "pt}}\n"
                + "\\pgfusepath{fill}\n";
        doc += body_;
        // Emit deferred images + \pgfdeclareimage declarations.
        std::string decls;
        int idx = 0;
        for (auto& im : pendingImages_) {
            std::string name = base + "-img" + std::to_string(idx++) + ".png";
            auto png = pngBytes(im.rgba, im.w, im.h);
            if (png.empty()) continue;
            writeFile(path.parent_path() / name, png);
            decls += "\\pgfdeclareimage[width=" + num(float(im.rect.width) * kPt)
                + "pt,height=" + num(float(im.rect.height) * kPt)
                + "pt]{" + name + "}{" + name + "}\n";
            doc += "\\pgftext[at={\\pgfpoint{" + num(float(im.rect.x) * kPt)
                + "pt}{" + num((h_ - im.rect.y - im.rect.height) * kPt)
                + "pt}},left,bottom]{\\pgfuseimage{" + name + "}}\n";
        }
        doc = decls + doc + "\\endgroup\n";
        return writeFile(path, doc);
    }

private:
    static constexpr float kPt = 0.72f;  // px(100dpi) → pt
    std::string pt(Point2D p) const {
        return "\\pgfpoint{" + num(p.x * kPt) + "pt}{"
             + num((h_ - p.y) * kPt) + "pt}";
    }
    std::string colorCmd(Color c, const char* kind) {
        std::string name = "vc" + std::to_string(colorIdx_++);
        return "\\definecolor{" + name + "}{rgb}{" + num(c.r) + "," + num(c.g)
            + "," + num(c.b) + "}\\pgfset" + kind + "color{" + name + "}\n";
    }
    void setPen(const Pen& p) {
        body_ += colorCmd(p.color, "stroke")
            + "\\pgfsetlinewidth{" + num(p.width * kPt) + "pt}\n";
        if (!p.dashes.empty()) {
            body_ += "\\pgfsetdash{{";
            for (size_t i = 0; i < p.dashes.size(); ++i)
                body_ += (i ? "}{" : "") + num(p.dashes[i] * kPt) + "pt";
            body_ += "}}{" + num(p.dashOffset * kPt) + "pt}\n";
        }
    }
    static std::string pgfEscape(std::string_view s) {
        std::string out;
        for (char c : s) {
            if (c == '%' || c == '#' || c == '&' || c == '{' || c == '}')
                out += '\\';
            out += c;
        }
        return out;
    }

    struct PendingImage { Rect2D rect; uint32_t w, h; std::vector<uint8_t> rgba; };
    float w_, h_;
    VectorOptions opts_;
    std::string body_;
    int colorIdx_ = 0;
    std::vector<PendingImage> pendingImages_;
};
} // namespace

std::unique_ptr<VectorCanvas>
makePgfCanvas(float width, float height, const VectorOptions& opts) {
    return std::make_unique<PgfCanvas>(width, height, opts);
}

} // namespace volcano::render
