// volcano/render/VectorWritersPdf.cpp — PDF canvas writer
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

// ─── PDF ────────────────────────────────────────────────────────────────────

/// Minimal single-page PDF. All coordinates converted to PDF y-up points
/// (1 px = 1 pt at 100dpi ≈ figure-space units; we use px directly).
class PdfCanvas : public VectorCanvas {
public:
    PdfCanvas(float w, float h, VectorOptions o)
        : w_(w), h_(h), opts_(std::move(o)) {}

    void polyline(std::span<const Point2D> pts, const Pen& pen) override {
        if (pts.size() < 2) return;
        setPen(pen);
        content_ += num(pts[0].x) + " " + num(yUp(pts[0].y)) + " m\n";
        for (size_t i = 1; i < pts.size(); ++i)
            content_ += num(pts[i].x) + " " + num(yUp(pts[i].y)) + " l\n";
        content_ += "S\n";
    }

    void polygon(std::span<const Point2D> pts, Color fill,
                 const Pen* stroke) override {
        if (pts.size() < 3) return;
        content_ += "q\n" + pdfColor(fill) + " rg\n";
        setAlpha(fill.a);
        content_ += num(pts[0].x) + " " + num(yUp(pts[0].y)) + " m\n";
        for (size_t i = 1; i < pts.size(); ++i)
            content_ += num(pts[i].x) + " " + num(yUp(pts[i].y)) + " l\n";
        content_ += "h\n";
        if (stroke) {
            setPen(*stroke);
            content_ += "B\n";  // fill + stroke
        } else {
            content_ += "f\n";
        }
        content_ += "Q\n";
    }

    void text(Point2D base, std::string_view utf8, float sizePx,
              Color color, float rot) override {
        if (utf8.empty()) return;
        // rot: radians CW-positive in Y-down. Viewed in PDF's y-up device
        // space that is CCW-negative → θ_pdf = -rot, giving Tm =
        // [cosθ sinθ -sinθ cosθ x y] = [cos rot, -sin rot, sin rot, cos rot].
        float c = std::cos(rot), s = std::sin(rot);
        content_ += "BT /F1 " + num(sizePx) + " Tf " + pdfColor(color)
            + " rg\n" + num(c) + " " + num(-s) + " " + num(s) + " "
            + num(c) + " " + num(base.x) + " " + num(yUp(base.y))
            + " Tm\n(" + psEscape(toLatin1(utf8)) + ") Tj\nET\n";
    }

    void image(Rect2D r, uint32_t w, uint32_t h,
               std::span<const uint8_t> rgba) override {
        // Split RGB + alpha; register XObject (+ SMask).
        std::vector<uint8_t> rgb(size_t(w) * h * 3), alpha(size_t(w) * h);
        for (size_t i = 0; i < size_t(w) * h; ++i) {
            rgb[i * 3 + 0] = rgba[i * 4 + 0];
            rgb[i * 3 + 1] = rgba[i * 4 + 1];
            rgb[i * 3 + 2] = rgba[i * 4 + 2];
            alpha[i] = rgba[i * 4 + 3];
        }
        // Image rows are bottom-up in PDF when we place via cm; flip rows.
        std::vector<uint8_t> rgbF(rgb.size()), aF(alpha.size());
        for (uint32_t y = 0; y < h; ++y) {
            auto* src = rgb.data() + size_t(y) * w * 3;
            auto* dst = rgbF.data() + size_t(h - 1 - y) * w * 3;
            std::copy(src, src + size_t(w) * 3, dst);
            auto* sa = alpha.data() + size_t(y) * w;
            auto* da = aF.data() + size_t(h - 1 - y) * w;
            std::copy(sa, sa + w, da);
        }
        int smask = addImageObj(aF, w, h, "/DeviceGray");
        int img = addImageObj(rgbF, w, h, "/DeviceRGB", smask);
        float x = float(r.x), yTop = float(r.y);
        content_ += "q\n" + num(float(r.width)) + " 0 0 " + num(float(r.height))
            + " " + num(x) + " " + num(yUp(yTop + float(r.height)))
            + " cm\n/Im" + std::to_string(img) + " Do\nQ\n";
    }

    void pushClip(Rect2D r) override {
        content_ += "q\n" + num(float(r.x)) + " " + num(yUp(float(r.y + r.height)))
            + " " + num(float(r.width)) + " " + num(float(r.height))
            + " re\nW\nn\n";
    }
    void popClip() override { content_ += "Q\n"; }

    bool finish(const std::filesystem::path& path) override {
        // Object numbering: 1 Catalog, 2 Pages, 3 Page, 4 Contents,
        // 5 Font, 6.. image objects.
        auto stream = deflate({reinterpret_cast<const uint8_t*>(content_.data()),
                               content_.size()});
        std::vector<std::string> objs;
        objs.push_back("<< /Type /Catalog /Pages 2 0 R >>");
        objs.push_back("<< /Type /Pages /Kids [3 0 R] /Count 1 >>");
        std::string xobjs;
        for (size_t i = 0; i < imgObjects_.size(); ++i)
            xobjs += "/Im" + std::to_string(6 + i) + " "
                   + std::to_string(6 + i) + " 0 R ";
        objs.push_back("<< /Type /Page /Parent 2 0 R /MediaBox [0 0 "
            + num(w_) + " " + num(h_) + "] /Contents 4 0 R /Resources << "
            "/Font << /F1 5 0 R >> /XObject << " + xobjs
            + ">> /ExtGState << /GS0 << /ca 1 /CA 1 >> >> >> >>");
        objs.push_back("<< /Length " + std::to_string(stream.size())
            + (zlibAvailable() ? " /Filter /FlateDecode" : "")
            + " >>\nstream\n");
        objs.push_back("<< /Type /Font /Subtype /Type1 "
                       "/BaseFont /Helvetica /Encoding /WinAnsiEncoding >>");
        for (auto& o : imgObjects_) objs.push_back(o);

        std::string pdf = "%PDF-1.4\n%\xE2\xE3\xCF\xD3\n";
        std::vector<size_t> offsets;
        for (size_t i = 0; i < objs.size(); ++i) {
            offsets.push_back(pdf.size());
            pdf += std::to_string(i + 1) + " 0 obj\n" + objs[i] + "\n";
            if (i == 3) {  // contents stream body
                pdf.append(reinterpret_cast<const char*>(stream.data()),
                           stream.size());
                pdf += "\nendstream\n";
            }
            pdf += "endobj\n";
        }
        size_t xref = pdf.size();
        pdf += "xref\n0 " + std::to_string(objs.size() + 1)
             + "\n0000000000 65535 f \n";
        for (auto off : offsets) {
            char buf[32];
            std::snprintf(buf, sizeof(buf), "%010zu 00000 n \n", off);
            pdf += buf;
        }
        pdf += "trailer\n<< /Size " + std::to_string(objs.size() + 1)
             + " /Root 1 0 R /Info << /Producer (VolcanoPlot)";
        for (auto& [k, v] : opts_.metadata)
            pdf += " /" + k + " (" + psEscape(toLatin1(v)) + ")";
        pdf += " >> >>\nstartxref\n" + std::to_string(xref) + "\n%%EOF\n";
        return writeFile(path, pdf);
    }

private:
    float yUp(float y) const { return h_ - y; }
    void setPen(const Pen& p) {
        content_ += "q\n" + pdfColor(p.color) + " RG\n" + num(p.width) + " w\n";
        setAlpha(p.color.a);
        int cap = p.cap == plot::CapStyle::Round ? 1
                : p.cap == plot::CapStyle::Projecting ? 2 : 0;
        int join = p.join == plot::JoinStyle::Round ? 1
                 : p.join == plot::JoinStyle::Bevel ? 2 : 0;
        content_ += std::to_string(cap) + " J " + std::to_string(join) + " j\n";
        if (!p.dashes.empty()) {
            content_ += "[";
            for (float d : p.dashes) content_ += num(d) + " ";
            content_ += "] " + num(p.dashOffset) + " d\n";
        }
    }
    void setAlpha(float) {}  // GS0 placeholder (uniform alpha default 1)
    int addImageObj(const std::vector<uint8_t>& data, uint32_t w, uint32_t h,
                    const char* cs, int smask = -1) {
        auto enc = deflate(data);
        std::string obj = "<< /Type /XObject /Subtype /Image /Width "
            + std::to_string(w) + " /Height " + std::to_string(h)
            + " /ColorSpace " + cs + " /BitsPerComponent 8"
            + (zlibAvailable() ? " /Filter /FlateDecode" : "")
            + (smask >= 0 ? " /SMask " + std::to_string(smask) + " 0 R" : "")
            + " /Length " + std::to_string(enc.size()) + " >>\nstream\n";
        obj.append(reinterpret_cast<const char*>(enc.data()), enc.size());
        obj += "\nendstream";
        imgObjects_.push_back(std::move(obj));
        return int(6 + imgObjects_.size() - 1);  // object number
    }

    float w_, h_;
    VectorOptions opts_;
    std::string content_;
    std::vector<std::string> imgObjects_;
};
} // namespace

std::unique_ptr<VectorCanvas>
makePdfCanvas(float width, float height, const VectorOptions& opts) {
    return std::make_unique<PdfCanvas>(width, height, opts);
}

} // namespace volcano::render
