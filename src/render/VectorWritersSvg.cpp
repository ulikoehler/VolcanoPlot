// volcano/render/VectorWritersSvg.cpp — SVG canvas writer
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

// ─── SVG ────────────────────────────────────────────────────────────────────

class SvgCanvas : public VectorCanvas {
public:
    SvgCanvas(float w, float h, VectorOptions o)
        : w_(w), h_(h), opts_(std::move(o)) {}

    void polyline(std::span<const Point2D> pts, const Pen& pen) override {
        if (pts.size() < 2) return;
        body_ += "<path d=\"" + pathData(pts, false) + "\" fill=\"none\" "
               + penAttrs(pen) + "/>\n";
    }

    void polygon(std::span<const Point2D> pts, Color fill,
                 const Pen* stroke) override {
        if (pts.size() < 3) return;
        body_ += "<path d=\"" + pathData(pts, true) + "\" fill=\""
               + cssColor(fill) + "\" fill-opacity=\"" + num(fill.a) + "\"";
        body_ += stroke ? " " + penAttrs(*stroke) : " stroke=\"none\"";
        body_ += "/>\n";
    }

    void text(Point2D base, std::string_view utf8, float sizePx,
              Color color, float rot) override {
        if (utf8.empty()) return;
        // rot: radians CCW-positive (mpl). SVG rotate(deg) turns CW in
        // its y-down frame — negate for the visual mpl direction.
        float deg = -rot * 180.0f / float(M_PI);
        body_ += "<text x=\"" + num(base.x) + "\" y=\"" + num(base.y)
               + "\" font-family=\"DejaVu Sans\" font-size=\""
               + num(sizePx) + "\" fill=\"" + cssColor(color)
               + "\" fill-opacity=\"" + num(color.a) + "\"";
        if (rot != 0.0f)
            body_ += " transform=\"rotate(" + num(deg) + " " + num(base.x)
                   + " " + num(base.y) + ")\"";
        body_ += ">" + xmlEscape(utf8) + "</text>\n";
    }

    void image(Rect2D r, uint32_t w, uint32_t h,
               std::span<const uint8_t> rgba) override {
        auto png = pngBytes(rgba, w, h);
        if (png.empty()) return;
        body_ += "<image x=\"" + num(float(r.x)) + "\" y=\"" + num(float(r.y))
               + "\" width=\"" + num(float(r.width)) + "\" height=\""
               + num(float(r.height))
               + "\" preserveAspectRatio=\"none\" href=\"data:image/png;"
                 "base64," + encode::base64Encode(png) + "\"/>\n";
    }

    void pushClip(Rect2D r) override {
        clipDefs_ += "<clipPath id=\"c" + std::to_string(nClips_)
                   + "\"><rect x=\"" + num(float(r.x)) + "\" y=\""
                   + num(float(r.y)) + "\" width=\"" + num(float(r.width))
                   + "\" height=\"" + num(float(r.height)) + "\"/></clipPath>\n";
        body_ += "<g clip-path=\"url(#c" + std::to_string(nClips_++)
               + ")\">\n";
    }
    void popClip() override { body_ += "</g>\n"; }

    bool finish(const std::filesystem::path& path) override {
        std::string doc = "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n<svg"
            " xmlns=\"http://www.w3.org/2000/svg\""
            " xmlns:xlink=\"http://www.w3.org/1999/xlink\" width=\""
            + num(w_) + "\" height=\"" + num(h_) + "\" viewBox=\"0 0 "
            + num(w_) + " " + num(h_) + "\">\n";
        for (auto& [k, v] : opts_.metadata)
            doc += "<!-- " + k + ": " + xmlEscape(v) + " -->\n";
        // Accessibility: SVG <title>/<desc> are exposed to screen
        // readers (mpl emits these from the 'Title'/'Description'
        // savefig metadata keys).
        if (auto it = opts_.metadata.find("Title");
            it != opts_.metadata.end())
            doc += "<title>" + xmlEscape(it->second) + "</title>\n";
        if (auto it = opts_.metadata.find("Description");
            it != opts_.metadata.end())
            doc += "<desc>" + xmlEscape(it->second) + "</desc>\n";
        if (!clipDefs_.empty()) doc += "<defs>\n" + clipDefs_ + "</defs>\n";
        if (opts_.facecolor.a > 0)
            doc += "<rect width=\"100%\" height=\"100%\" fill=\""
                 + cssColor(opts_.facecolor) + "\"/>\n";
        doc += body_ + "</svg>\n";
        return writeFile(path, doc);
    }

private:
    std::string pathData(std::span<const Point2D> pts, bool closed) {
        std::string d = "M " + num(pts[0].x) + " " + num(pts[0].y);
        for (size_t i = 1; i < pts.size(); ++i)
            d += " L " + num(pts[i].x) + " " + num(pts[i].y);
        if (closed) d += " Z";
        return d;
    }
    std::string penAttrs(const Pen& p) {
        std::string s = "stroke=\"" + cssColor(p.color)
            + "\" stroke-opacity=\"" + num(p.color.a)
            + "\" stroke-width=\"" + num(p.width) + "\"";
        if (!p.dashes.empty()) {
            s += " stroke-dasharray=\"";
            for (size_t i = 0; i < p.dashes.size(); ++i)
                s += (i ? "," : "") + num(p.dashes[i]);
            s += "\"";
            if (p.dashOffset != 0)
                s += " stroke-dashoffset=\"" + num(p.dashOffset) + "\"";
        }
        if (p.cap == plot::CapStyle::Round) s += " stroke-linecap=\"round\"";
        else if (p.cap == plot::CapStyle::Projecting)
            s += " stroke-linecap=\"square\"";
        if (p.join == plot::JoinStyle::Round) s += " stroke-linejoin=\"round\"";
        else if (p.join == plot::JoinStyle::Bevel)
            s += " stroke-linejoin=\"bevel\"";
        return s;
    }

    float w_, h_;
    VectorOptions opts_;
    std::string body_, clipDefs_;
    int nClips_ = 0;
};
} // namespace

std::unique_ptr<VectorCanvas>
makeSvgCanvas(float width, float height, const VectorOptions& opts) {
    return std::make_unique<SvgCanvas>(width, height, opts);
}

} // namespace volcano::render
