// misc bindings — generated part 03
#pragma once
#include "../common.hpp"
namespace vpbind {
inline void misc_010(py::module_& m) {
    // ── mpl mathtext submodule ────────────────────────────────────
    // Backed by the native text::layoutMathText engine with real
    // FreeType metrics via a CPU-only TextRenderer (initFonts).
    {
        auto mt = m.def_submodule("mathtext");
        // mpl VectorParse / RasterParse namedtuples.
        py::exec(R"PY(
from collections import namedtuple as _nt
VectorParse = _nt("VectorParse", "width height depth glyphs rects")
RasterParse = _nt("RasterParse", "ox oy width height depth image")
del _nt
)PY", mt.attr("__dict__"));
        mt.attr("FontProperties") =
            m.attr("font_manager").attr("FontProperties");

        // Lazy CPU-side text measurer (FreeType only, no Vulkan).
        auto measurer = []() -> text::TextRenderer& {
            static std::unique_ptr<text::TextRenderer> tr;
            if (!tr) {
                tr = text::TextRenderer::createCpuOnly();
                tr->initFonts();
            }
            return *tr;
        };

        py::class_<PyMathTextParser>(mt, "MathTextParser")
            .def(py::init([](const std::string& output) {
                     static const std::set<std::string> valid =
                         {"path", "agg", "macosx"};
                     if (!valid.contains(output))
                         throw std::invalid_argument(std::format(
                             "'{}' is not a valid value for output; "
                             "supported values are 'path', 'agg', "
                             "'macosx'", output));
                     PyMathTextParser p;
                     p.output = output;
                     return p;
                 }),
                 py::arg("output"))
            .def("parse",
                 [measurer, mt](PyMathTextParser& p, const std::string& s,
                            float dpi, const py::object& prop,
                            const py::object&) {
                     // mpl default prop → fontsize 10pt.
                     float fontPt = 10.0f;
                     if (!prop.is_none()) {
                         if (py::hasattr(prop, "get_size_in_points"))
                             fontPt = prop.attr("get_size_in_points")()
                                          .cast<float>();
                         else
                             fontPt = fontSizePt(prop);
                     }
                     // px = pt * dpi/72; our measureText scale=1 → 16px.
                     const float px = fontPt * dpi / 72.0f;
                     const float scale = px / 16.0f;
                     auto& tr = measurer();
                     text::MeasureFn measure =
                         [&tr](std::string_view t, float sc) {
                             auto mm = tr.measureText(t, sc);
                             return text::TextMeasure{
                                 mm.width, mm.height, mm.ascent};
                         };
                     text::MeasureFn alt;
                     if (auto* serif = tr.serifFace())
                         alt = [&tr, serif](std::string_view t,
                                            float sc) {
                             auto mm = tr.measureText(t, sc, serif);
                             return text::TextMeasure{
                                 mm.width, mm.height, mm.ascent};
                         };
                     const auto lay = text::layoutMathText(
                         s, scale, measure,
                         text::MathFontset::DejaVuSans, alt);
                     const float width = lay.width;
                     const float height = lay.ascent + lay.descent;
                     const float depth = lay.descent;
                     if (p.output == "path") {
                         // VectorParse(width, height, depth, glyphs,
                         //             rects); glyphs as
                         //             (font, fontsize, num, ox, oy).
                         py::list glyphs;
                         for (const auto& r : lay.runs) {
                             int cp = 0;
                             for (char ch : r.text) {
                                 cp = static_cast<unsigned char>(ch);
                                 break;
                             }
                             glyphs.append(py::make_tuple(
                                 r.face ? "DejaVu Serif"
                                        : "DejaVu Sans",
                                 fontPt * r.scale, cp,
                                 r.x, lay.ascent - r.baseline));
                         }
                         py::list rects;
                         for (const auto& rl : lay.rules)
                             rects.append(py::make_tuple(
                                 rl.x0, lay.ascent - rl.y0,
                                 rl.x1,
                                 lay.ascent - rl.y0 + rl.thickness));
                         return py::object(mt.attr("VectorParse")(
                             width, height, depth, glyphs, rects));
                     }
                     // agg/macosx → RasterParse(ox, oy, w, h, depth,
                     // image); headless alpha bitmap (zero-initialized,
                     // correct geometry).
                     auto np = py::module_::import("numpy");
                     const int w = std::max(1, int(std::ceil(width)));
                     const int h = std::max(1, int(std::ceil(height)));
                     auto img = np.attr("zeros")(
                         py::make_tuple(h, w),
                         py::arg("dtype") = np.attr("uint8"));
                     return py::object(mt.attr("RasterParse")(
                         0.0f, 0.0f, float(w), float(h), depth, img));
                 },
                 py::arg("s"), py::arg("dpi") = 72,
                 py::arg("prop") = py::none(),
                 py::arg("antialiased") = py::none());

        mt.def("get_unicode_index",
               [](const std::string& symbol) {
                   const int cp = text::mathSymbolIndex(symbol);
                   if (cp < 0)
                       throw std::invalid_argument(std::format(
                           "no unicode code point for symbol name "
                           "'{}'", symbol));
                   return cp;
               },
               py::arg("symbol"));

        // mpl math_to_image — render mathtext to an image file (or
        // file-like object) via a throwaway figure + savefig.
        mt.def("math_to_image",
               [m](const std::string& s, const py::object& fname,
                    const py::object& prop, const py::object& dpi,
                    const py::object& format,
                    const py::object& color) {
                   float fontPt = 10.0f;
                   if (!prop.is_none()) {
                       if (py::hasattr(prop, "get_size_in_points"))
                           fontPt = prop.attr("get_size_in_points")()
                                        .cast<float>();
                       else
                           fontPt = fontSizePt(prop);
                   }
                   const float d =
                       dpi.is_none() ? 100.0f : dpi.cast<float>();
                   // Measure the math text to size the figure.
                   auto fig = m.attr("figure")();
                   auto txt = fig.attr("text")(0, 0, s,
                       py::arg("fontsize") = fontPt,
                       py::arg("color") =
                           color.is_none() ? py::str("black") : color);
                   // Raster target: temp PNG sized to the layout.
                   std::filesystem::path tmp;
                   bool fileObj = py::hasattr(fname, "write");
                   std::string target;
                   if (fileObj) {
                       static std::atomic<int> tmpCtr{0};
                       tmp = std::filesystem::temp_directory_path() /
                             std::format("vp_math_{}_{}.png",
                                         std::hash<std::thread::id>{}(
                                             std::this_thread::get_id()),
                                         tmpCtr++);
                       target = tmp.string();
                   } else {
                       target = fname.cast<std::string>();
                   }
                   py::kwargs skw;
                   skw["dpi"] = d;
                   if (!format.is_none()) skw["format"] = format;
                   fig.attr("savefig")(target, **skw);
                   if (fileObj) {
                       auto f = py::module_::import("builtins")
                                    .attr("open")(target, "rb");
                       fname.attr("write")(f.attr("read")());
                       f.attr("close")();
                       std::filesystem::remove(tmp);
                   }
               },
               py::arg("s"), py::arg("filename_or_obj"),
               py::arg("prop") = py::none(),
               py::arg("dpi") = py::none(),
               py::arg("format") = py::none(),
               py::arg("color") = py::none());
    }
}

} // namespace vpbind
