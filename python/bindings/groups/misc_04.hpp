// misc bindings — generated part 04
#pragma once
#include "../common.hpp"
#if defined(VOLCANO_GPU_ENCODE)
#include "volcano/encode/GpuVariantEncoder.hpp"
#endif
namespace vpbind {
inline void misc_011(auto&& capOf, py::class_<render::MplCanvas>& cls_misc_2, auto&& colorOf, auto&& floatsOf, auto&& joinOf, py::module_& m, auto&& rectOf, auto&& ringOf, auto&& u8sOf) {
    cls_misc_2.def_static("headless",
            [](uint32_t w, uint32_t h) {
                return render::MplCanvas::headless(w, h);
            },
            py::arg("width"), py::arg("height"));
    cls_misc_2.def_static("windowed",
            [](uint32_t w, uint32_t h, const std::string& title)
                -> std::unique_ptr<render::MplCanvas> {
                return render::MplCanvas::windowed(w, h, title);
            },
            py::arg("width"), py::arg("height"),
            py::arg("title") = "");
    cls_misc_2.def("extent", [](const render::MplCanvas& c) {
            auto e = c.extent();
            return py::make_tuple(e.width, e.height);
        });
    cls_misc_2.def("is_window", &render::MplCanvas::isWindow);
    cls_misc_2.def("resize", &render::MplCanvas::resize,
             py::arg("width"), py::arg("height"));
    cls_misc_2.def("begin_frame", &render::MplCanvas::beginFrame);
    cls_misc_2.def("end_frame", &render::MplCanvas::endFrame);
    cls_misc_2.def("clear",
             [colorOf](render::MplCanvas& c, py::handle col) {
                 c.clear(colorOf(col));
             },
             py::arg("color"));
    cls_misc_2.def("readback", [](const render::MplCanvas& c) {
            return py::bytes(
                reinterpret_cast<const char*>(c.readback().data()),
                py::ssize_t(c.readback().size()));
        });
    cls_misc_2.def("path",
             [colorOf, floatsOf, u8sOf, ringOf, joinOf, capOf, rectOf](
                 render::MplCanvas& c, py::handle verts,
                 py::handle codes, py::handle face, py::handle edge,
                 float lw, py::handle dash, const std::string& join,
                 const std::string& cap, py::handle hatch,
                 py::handle hatchColor, py::handle clip,
                 py::handle clipring) {
                 auto v = floatsOf(verts);
                 auto cd = u8sOf(codes);
                 float dashOff = 0;
                 std::vector<float> seq;
                 if (!dash.is_none()) {
                     auto d = dash.cast<py::tuple>();
                     dashOff = d[0].cast<float>();
                     for (auto x : py::cast<py::sequence>(d[1]))
                         seq.push_back(x.cast<float>());
                 }
                 c.path(v, cd, colorOf(face), true, colorOf(edge),
                        lw, dashOff, seq, joinOf(join), capOf(cap),
                        hatch.is_none()
                            ? "" : hatch.cast<std::string>(),
                        colorOf(hatchColor),
                        rectOf(clip), ringOf(clipring));
             },
             py::arg("verts"), py::arg("codes"), py::arg("face"),
             py::arg("edge"), py::arg("linewidth"), py::arg("dashes"),
             py::arg("join"), py::arg("cap"), py::arg("hatch"),
             py::arg("hatch_color"), py::arg("clip"),
             py::arg("clipring"));
    cls_misc_2.def("image",
             [rectOf](render::MplCanvas& c, py::bytes data,
                      uint32_t w, uint32_t h, py::handle dst,
                      int interp, py::handle clip) {
                 std::string d = data;
                 auto dr = rectOf(dst).value_or(
                     plot::Rect2D{0, 0, w, h});
                 c.image({reinterpret_cast<const uint8_t*>(d.data()),
                          d.size()},
                         w, h, dr, interp, rectOf(clip));
             },
             py::arg("rgba"), py::arg("w"), py::arg("h"),
             py::arg("dst"), py::arg("interp"), py::arg("clip"));
    cls_misc_2.def("text",
             [colorOf, rectOf](render::MplCanvas& c, float x, float y,
                               const std::string& s, float sizePx,
                               py::handle color, float rotDeg,
                               const std::string& family,
                               const std::string& style,
                               const std::string& weight,
                               py::handle clip) {
                 c.text(x, y, s, sizePx, colorOf(color), rotDeg,
                        family, style, weight, rectOf(clip));
             },
             py::arg("x"), py::arg("y"), py::arg("s"),
             py::arg("size_px"), py::arg("color"),
             py::arg("rotation_deg"), py::arg("family"),
             py::arg("style"), py::arg("weight"), py::arg("clip"));
    cls_misc_2.def("math_text",
             [colorOf, rectOf](render::MplCanvas& c, float x, float y,
                               const std::string& s, float sizePx,
                               py::handle color, float rotDeg,
                               const std::string& fontset,
                               const std::string& family,
                               const std::string& style,
                               const std::string& weight,
                               py::handle clip) {
                 c.mathText(x, y, s, sizePx, colorOf(color), rotDeg,
                            fontset, family, style, weight,
                            rectOf(clip));
             },
             py::arg("x"), py::arg("y"), py::arg("s"),
             py::arg("size_px"), py::arg("color"),
             py::arg("rotation_deg"), py::arg("fontset"),
             py::arg("family"), py::arg("style"),
             py::arg("weight"), py::arg("clip"));
    cls_misc_2.def("gouraud",
             [colorOf, rectOf](render::MplCanvas& c, float x0, float y0,
                               float x1, float y1, float x2, float y2,
                               py::handle c0, py::handle c1,
                               py::handle c2, py::handle clip) {
                 c.gouraud(x0, y0, x1, y1, x2, y2, colorOf(c0),
                           colorOf(c1), colorOf(c2), rectOf(clip));
             },
             py::arg("x0"), py::arg("y0"), py::arg("x1"),
             py::arg("y1"), py::arg("x2"), py::arg("y2"),
             py::arg("c0"), py::arg("c1"), py::arg("c2"),
             py::arg("clip"));
    cls_misc_2.def("tris",
             [floatsOf, rectOf](render::MplCanvas& c,
                                py::handle verts, py::handle colors,
                                py::handle clip) {
                 c.tris(floatsOf(verts), floatsOf(colors),
                        rectOf(clip));
             },
             py::arg("verts"), py::arg("colors"), py::arg("clip"));
    cls_misc_2.def("instances",
             [colorOf, floatsOf, u8sOf, joinOf, capOf, rectOf](
                 render::MplCanvas& c, py::handle tplv,
                 py::handle tplc, py::handle xy, py::handle rgba,
                 py::handle uniform, float lw,
                 const std::string& join, const std::string& cap,
                 py::handle ergba, py::handle euniform,
                 py::handle iscale, py::handle clip) {
                 c.instances(floatsOf(tplv), u8sOf(tplc),
                             floatsOf(xy), floatsOf(rgba),
                             colorOf(uniform), lw, joinOf(join),
                             capOf(cap), floatsOf(ergba),
                             colorOf(euniform), floatsOf(iscale),
                             rectOf(clip));
             },
             py::arg("tpl_verts"), py::arg("tpl_codes"),
             py::arg("inst_xy"), py::arg("inst_rgba"),
             py::arg("uniform_face"), py::arg("linewidth"),
             py::arg("join"), py::arg("cap"), py::arg("edge_rgba"),
             py::arg("uniform_edge"), py::arg("inst_scale"),
             py::arg("clip"));
    cls_misc_2.def("points",
             [colorOf, floatsOf, rectOf](
                 render::MplCanvas& c, py::handle xy,
                 py::handle rgba, py::handle sizes,
                 py::handle uniform, float code, float fill,
                 float sides, float angle, py::handle clip) {
                 c.points(floatsOf(xy), floatsOf(rgba),
                          floatsOf(sizes), colorOf(uniform),
                          code, fill, sides, angle,
                          rectOf(clip));
             },
             py::arg("xy"), py::arg("rgba"), py::arg("sizes"),
             py::arg("uniform"), py::arg("code"), py::arg("fill"),
             py::arg("sides"), py::arg("angle"), py::arg("clip"));
    cls_misc_2.def_property_readonly("max_point_size",
             &render::MplCanvas::maxPointSize);
    cls_misc_2.def("measure_text",
             [](render::MplCanvas& c, const std::string& s,
                float sizePx, const std::string& family,
                const std::string& style, const std::string& weight) {
                 auto m = c.measureText(s, sizePx, family, style,
                                        weight);
                 return py::make_tuple(m.width, m.height, m.ascent);
             },
             py::arg("s"), py::arg("size_px"), py::arg("family"),
             py::arg("style"), py::arg("weight"));
    cls_misc_2.def("measure_math",
             [](render::MplCanvas& c, const std::string& s,
                float sizePx, const std::string& fontset,
                const std::string& family, const std::string& style,
                const std::string& weight) {
                 auto m = c.measureMath(s, sizePx, fontset, family,
                                        style, weight);
                 return py::make_tuple(m.width, m.height, m.ascent);
             },
             py::arg("s"), py::arg("size_px"), py::arg("fontset"),
             py::arg("family"), py::arg("style"), py::arg("weight"));
    cls_misc_2.def("poll_events", &render::MplCanvas::pollEvents);
    cls_misc_2.def("take_events",
             [](render::MplCanvas& c) {
                 py::list out;
                 for (const auto& e : c.takeEvents()) {
                     const char* tn = "";
                     using T = backend::InputEvent::Type;
                     switch (e.type) {
                     case T::ButtonPress:   tn = "press"; break;
                     case T::ButtonRelease: tn = "release"; break;
                     case T::Motion:        tn = "motion"; break;
                     case T::Scroll:        tn = "scroll"; break;
                     case T::KeyPress:      tn = "keypress"; break;
                     case T::KeyRelease:    tn = "keyrelease"; break;
                     case T::TextInput:     tn = "text"; break;
                     case T::Resize:        tn = "resize"; break;
                     case T::Quit:          tn = "quit"; break;
                     }
                     out.append(py::make_tuple(
                         tn, e.x, e.y, e.button, e.buttons,
                         e.dblclick, e.step, std::string(1, e.key),
                         e.keycode, e.text, e.shift, e.ctrl, e.alt,
                         e.width, e.height));
                 }
                 return out;
             });
    cls_misc_2.def("set_title", &render::MplCanvas::setTitle,
             py::arg("title"));
    cls_misc_2.def("toggle_fullscreen",
             &render::MplCanvas::toggleFullscreen);
}

inline void misc_012(auto&& mp) {
    mp.def("decimate_polyline",
           [](py::handle verts, py::handle codes,
              double m00, double m01, double m02,
              double m10, double m11, double m12,
              int width) -> py::object {
        // px = m00*x + m01*y + m02, py = m10*x + m11*y + m12.
        // Require (near-)diagonal: pixel column driven by data x.
        if (width <= 0 || m00 == 0.0 ||
            !std::isfinite(m00) || !std::isfinite(m11) ||
            std::abs(m01) > 1e-6 || std::abs(m10) > 1e-6)
            return py::none();
        auto va = py::array_t<double,
            py::array::c_style | py::array::forcecast>::ensure(verts);
        if (!va || va.ndim() != 2 || va.shape(1) != 2 ||
            va.shape(0) < 4)
            return py::none();
        const size_t n = size_t(va.shape(0));
        const double* vd = va.data();
        // Run boundaries from MOVETO codes; anything beyond
        // MOVETO/LINETO (curves, closepoly) declines.
        std::vector<size_t> bounds;
        if (!codes.is_none()) {
            auto ca = py::array_t<uint8_t,
                py::array::c_style | py::array::forcecast>::ensure(
                codes);
            if (!ca || size_t(ca.size()) != n) return py::none();
            const uint8_t* cd = ca.data();
            for (size_t i = 0; i < n; ++i) {
                if (cd[i] == plot::Path::MoveTo) bounds.push_back(i);
                else if (cd[i] != plot::Path::LineTo)
                    return py::none();
            }
        }
        if (bounds.empty()) bounds.push_back(0);
        bounds.push_back(n);

        std::vector<plot::Point2D> pts(n);
        for (size_t i = 0; i < n; ++i)
            pts[i] = {float(vd[2 * i]), float(vd[2 * i + 1])};

        std::vector<double> ov;
        std::vector<uint8_t> oc;
        size_t covered = 0;
        for (size_t r = 0; r + 1 < bounds.size(); ++r) {
            size_t s = bounds[r], e = bounds[r + 1];
            if (e - s < 2) continue;
            for (auto& run : plot::envelopeDecimateData(
                     std::span<const plot::Point2D>{pts.data() + s,
                                                    e - s},
                     float(m02), float(m00), 0, width - 1)) {
                covered += run.size() / 2;
                bool first = true;
                for (auto p : run) {
                    ov.push_back(double(p.x));
                    ov.push_back(m11 * double(p.y) + m12);
                    oc.push_back(first ? plot::Path::MoveTo
                                       : plot::Path::LineTo);
                    first = false;
                }
            }
        }
        // Only worth it when ≥4 input points collapse per column.
        if (oc.empty() || covered * 4 >= n) return py::none();
        py::array_t<double> va_out({oc.size(), size_t(2)});
        std::memcpy(va_out.mutable_data(), ov.data(),
                    ov.size() * sizeof(double));
        py::array_t<uint8_t> ca_out(oc.size());
        std::memcpy(ca_out.mutable_data(), oc.data(), oc.size());
        return py::make_tuple(va_out, ca_out);
    },
    py::arg("verts"), py::arg("codes"),
    py::arg("m00"), py::arg("m01"), py::arg("m02"),
    py::arg("m10"), py::arg("m11"), py::arg("m12"),
    py::arg("width"));
}

inline void misc_013(auto&& mp) {
    mp.def("png_encode",
           [](py::bytes rgba, uint32_t w, uint32_t h, float dpi,
              py::handle metadata) -> py::object {
        std::string buf = rgba;
        if (buf.size() < size_t(w) * h * 4) return py::none();
        encode::CpuPngEncoder enc;
        enc.setDpi(dpi);
        if (!metadata.is_none()) {
            std::map<std::string, std::string> mm;
            for (auto kv : metadata.cast<py::dict>())
                mm[kv.first.cast<std::string>()] =
                    kv.second.cast<std::string>();
            enc.setMetadata(std::move(mm));
        }
        auto r = enc.encode(
            {reinterpret_cast<const uint8_t*>(buf.data()),
             buf.size()}, w, h);
        if (!r.success) return py::none();
        return py::bytes(
            reinterpret_cast<const char*>(r.bytes.data()),
            py::ssize_t(r.bytes.size()));
    },
    py::arg("rgba"), py::arg("w"), py::arg("h"), py::arg("dpi"),
    py::arg("metadata"));

    // Encode a rendered RGBA frame into multiple image variants entirely
    // in memory — used by the mpl backend's print_variants path. Variant
    // specs accept the same dicts as fig.savefig_variants; `path` acts as
    // a label (format is inferred from it unless `format` is set).
    mp.def("variants_encode",
           [](py::bytes rgba, uint32_t w, uint32_t h, float dpi,
              const py::object& variants, py::handle metadata)
               -> py::object {
        std::string buf = rgba;
        if (buf.size() < size_t(w) * h * 4) return py::none();
        auto specs = parseVariantSpecs(variants);
        encode::SaveOptions base;
        // The RGBA frame is already rendered at figure dpi — canvasDpi
        // must match or prepareImage would rescale by dpi/canvasDpi.
        base.dpi = dpi;
        base.canvasDpi = dpi;
        if (!metadata.is_none()) {
            for (auto kv : metadata.cast<py::dict>())
                base.metadata[kv.first.cast<std::string>()] =
                    py::str(kv.second).cast<std::string>();
        }
        // The GPU variant pipeline shares one command queue — serialize
        // calls so concurrent canvases can't interleave submissions.
        static std::mutex gpuMtx;
        std::unique_lock<std::mutex> gpuLock(gpuMtx);
#if defined(VOLCANO_GPU_ENCODE)
        // The encoder stores raw Vulkan handles — the GpuContext that
        // owns the device/allocator must stay alive for its lifetime.
        static std::shared_ptr<backend::GpuContext> gpuCtx;
        static std::unique_ptr<encode::GpuVariantEncoder> gpu;
        if (!gpu) {
            try {
                gpuCtx = backend::sharedGpuContext();
                gpu = std::make_unique<encode::GpuVariantEncoder>(
                    gpuCtx->device.handle(),
                    gpuCtx->device.graphicsQueue(),
                    gpuCtx->graphicsPool.handle(),
                    gpuCtx->allocator.handle());
            } catch (const std::exception&) {
                gpu.reset();
                gpuCtx.reset();
            }
        }
        auto results = encode::saveImageVariantsToMemory(
            {reinterpret_cast<const uint8_t*>(buf.data()), buf.size()},
            w, h, specs, base, gpu.get());
#else
        auto results = encode::saveImageVariantsToMemory(
            {reinterpret_cast<const uint8_t*>(buf.data()), buf.size()},
            w, h, specs, base);
#endif
        return variantResultsToList(results);
    },
    py::arg("rgba"), py::arg("w"), py::arg("h"), py::arg("dpi"),
    py::arg("variants"), py::arg("metadata") = py::none());
}

} // namespace vpbind
