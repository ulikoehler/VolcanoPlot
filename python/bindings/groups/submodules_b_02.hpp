// submodules_b bindings — generated part 02
#pragma once
#include "../common.hpp"
namespace vpbind {
inline void submodules_b_005(auto&& fmMod) {
    fmMod.def("findSystemFonts",
              [](const py::object& fontpaths,
                 const std::string& fontext) {
                  (void)fontext;
                  std::vector<PyFontEntry> entries;
                  if (fontpaths.is_none()) {
                      entries = scanSystemFonts();
                  } else {
                      for (auto h : py::cast<py::list>(fontpaths)) {
                          std::filesystem::path d =
                              py::cast<std::string>(h);
                          if (!std::filesystem::exists(d)) continue;
                          for (auto& e :
                               std::filesystem::
                                   recursive_directory_iterator(d)) {
                              if (!e.is_regular_file()) continue;
                              auto ext =
                                  e.path().extension().string();
                              std::transform(ext.begin(), ext.end(),
                                             ext.begin(), ::tolower);
                              if (ext == ".ttf" || ext == ".otf") {
                                  PyFontEntry fe;
                                  fe.fname = e.path().string();
                                  entries.push_back(fe);
                              }
                          }
                      }
                  }
                  py::list out;
                  for (const auto& e : entries) out.append(e.fname);
                  return out;
              },
              py::arg("fontpaths") = py::none(),
              py::arg("fontext") = "ttf");
}

inline void submodules_b_006(auto&& fmMod) {
    fmMod.def("findfont",
              [](const py::object& prop,
                 const py::object& fontext,
                 const py::object& directory,
                 bool fallback_to_default,
                 bool rebuild_if_missing) {
                  (void)fontext; (void)directory;
                  (void)rebuild_if_missing;
                  return findFontPath(fontPropsFromAny(prop),
                                      fallback_to_default);
              },
              py::arg("prop"), py::arg("fontext") = "ttf",
              py::arg("directory") = py::none(),
              py::arg("fallback_to_default") = true,
              py::arg("rebuild_if_missing") = true);
}

inline void submodules_b_007(auto&& fmMod, py::module_& m) {
    auto cls_submodules_b_1 = py::class_<PyFontEntry>(fmMod, "FontEntry");
    submodules_b_001(cls_submodules_b_1);
    auto cls_submodules_b_2 = py::class_<PyFontProps>(fmMod, "FontProperties");
    // mpl FontProperties — full field set.
    submodules_b_002(cls_submodules_b_2);
    submodules_b_003(fmMod);
    // ── mpl FontManager ──
    auto fontManager = std::make_shared<PyFontManager>();
    fontManager->ttflist = scanSystemFonts();
    theFontManager() = fontManager;
    py::class_<PyFontManager, std::shared_ptr<PyFontManager>>
        fmCls(fmMod, "FontManager");
    submodules_b_004(fmCls, m);
    fmMod.attr("fontManager") = py::cast(fontManager);
    submodules_b_005(fmMod);
    submodules_b_006(fmMod);
}

inline void submodules_b_008(auto&& imageMod, py::module_& m) {
    {
        // mpl image.imread — decode PNG/WebP to float32 RGBA [0,1].
        auto imread = [](const py::object& src,
                         const py::object& format) {
            (void)format;  // auto-detected from magic bytes
            std::optional<encode::DecodedImage> im;
            if (py::isinstance<py::bytes>(src)) {
                std::string b = src.cast<std::string>();
                im = encode::decodeImage(
                    {reinterpret_cast<const uint8_t*>(b.data()),
                     b.size()});
            } else if (py::isinstance<py::str>(src)) {
                im = encode::imread(src.cast<std::string>());
            } else if (py::hasattr(src, "read")) {
                std::string b =
                    py::bytes(src.attr("read")()).cast<std::string>();
                im = encode::decodeImage(
                    {reinterpret_cast<const uint8_t*>(b.data()),
                     b.size()});
            } else {
                throw py::type_error(
                    "imread expects a path, bytes, or file-like");
            }
            if (!im)
                throw std::runtime_error("imread: decode failed "
                                         "(unsupported or invalid image)");
            // mpl returns float32 in [0,1], shape (H,W,4).
            py::array_t<float> out(
                {py::ssize_t(im->height), py::ssize_t(im->width),
                 py::ssize_t(4)});
            auto r = out.mutable_unchecked<3>();
            for (uint32_t j = 0; j < im->height; ++j)
                for (uint32_t i = 0; i < im->width; ++i)
                    for (int c = 0; c < 4; ++c)
                        r(j, i, c) =
                            im->rgba[(size_t(j) * im->width + i) * 4 + c]
                            / 255.0f;
            return out;
        };
        // mpl image.imsave — encode an array to PNG/WebP.
        auto imsave = [](const py::object& fname, const py::object& arr,
                         const py::object& vmin, const py::object& vmax,
                         const py::object& cmap, const py::object& format,
                         const std::string& origin, float dpi,
                         const py::object& metadata) {
            std::string path = fname.cast<std::string>();
            std::string fmt = format.is_none()
                                  ? std::filesystem::path(path)
                                        .extension().string()
                                  : format.cast<std::string>();
            if (!fmt.empty() && fmt[0] == '.') fmt = fmt.substr(1);
            static const std::map<std::string, encode::ImageFormat>
                fmts = {{"png", encode::ImageFormat::Png},
                        {"webp", encode::ImageFormat::Webp},
                        {"bmp", encode::ImageFormat::Bmp},
                        {"raw", encode::ImageFormat::Raw},
                        {"rgba", encode::ImageFormat::Raw}};
            auto it = fmts.find(fmt);
            if (it == fmts.end())
                throw py::value_error(std::format(
                    "imsave: unsupported format '{}'", fmt));
            auto rgba = toRgba8Bytes(arr,
                                     cmap.is_none()
                                         ? "viridis"
                                         : cmap.cast<std::string>(),
                                     vmin, vmax, origin);
            auto enc = encode::createCpuEncoder(it->second);
            if (!enc)
                throw std::runtime_error("imsave: no encoder for " + fmt);
            if (!metadata.is_none()) {
                std::map<std::string, std::string> md;
                for (auto item : py::reinterpret_borrow<py::dict>(metadata))
                    md[item.first.cast<std::string>()] =
                        py::str(item.second).cast<std::string>();
                enc->setMetadata(std::move(md));
            }
            if (!enc->encodeToFile(rgba.bytes, rgba.w, rgba.h, path))
                throw std::runtime_error("imsave: encode failed");
        };
        imageMod.def("imread", imread, py::arg("fname"),
                     py::arg("format") = py::none());
        imageMod.def("imsave", imsave, py::arg("fname"), py::arg("arr"),
                     py::arg("vmin") = py::none(),
                     py::arg("vmax") = py::none(),
                     py::arg("cmap") = py::none(),
                     py::arg("format") = py::none(),
                     py::arg("origin") = "upper",
                     py::arg("dpi") = 100.0f,
                     py::arg("metadata") = py::none());
        // pyplot re-exports (mpl pyplot.imread/imsave).
        m.def("imread", imread, py::arg("fname"),
              py::arg("format") = py::none());
        m.def("imsave", imsave, py::arg("fname"), py::arg("arr"),
              py::arg("vmin") = py::none(), py::arg("vmax") = py::none(),
              py::arg("cmap") = py::none(),
              py::arg("format") = py::none(), py::arg("origin") = "upper",
              py::arg("dpi") = 100.0f, py::arg("metadata") = py::none());
        // mpl image.thumbnail — decode, downscale, encode.
        imageMod.def("thumbnail",
            [](const std::string& in, const std::string& out,
               float scale, const py::object& interp) {
                auto im = encode::imread(in);
                if (!im)
                    throw std::runtime_error("thumbnail: decode failed");
                uint32_t nw = std::max(1u, uint32_t(im->width * scale));
                uint32_t nh = std::max(1u, uint32_t(im->height * scale));
                std::vector<uint8_t> px(size_t(nw) * nh * 4);
                for (uint32_t j = 0; j < nh; ++j)
                    for (uint32_t i = 0; i < nw; ++i) {
                        uint32_t sj = uint32_t(j / scale),
                                 si = uint32_t(i / scale);
                        sj = std::min(sj, im->height - 1);
                        si = std::min(si, im->width - 1);
                        std::copy_n(&im->rgba[(size_t(sj) * im->width + si) * 4],
                                    4, &px[(size_t(j) * nw + i) * 4]);
                    }
                std::string ext = std::filesystem::path(out)
                                      .extension().string();
                if (!ext.empty() && ext[0] == '.') ext = ext.substr(1);
                auto fmt = ext == "webp" ? encode::ImageFormat::Webp
                                         : encode::ImageFormat::Png;
                auto enc = encode::createCpuEncoder(fmt);
                if (!enc ||
                    !enc->encodeToFile(px, nw, nh, out))
                    throw std::runtime_error("thumbnail: encode failed");
            },
            py::arg("in"), py::arg("out"), py::arg("scale") = 0.1f,
            py::arg("interpolation") = py::none());
    }
}

inline void submodules_b_009(auto&& styleMod) {
    styleMod.def("use",
                 [](const py::object& name) {
                     if (py::isinstance<py::str>(name))
                         return plot::style::use(
                             name.cast<std::string>());
                     return plot::style::use(
                         name.cast<std::vector<std::string>>());
                 });
    styleMod.def("available", [] { return plot::style::available(); });
    styleMod.def("context",
             [](const py::object& name) {
                 if (py::isinstance<py::str>(name))
                     return std::make_shared<PyStyleContext>(
                         plot::style::context(name.cast<std::string>()));
                 return std::make_shared<PyStyleContext>(
                     plot::style::context(
                         name.cast<std::vector<std::string>>()));
             });
}

inline void submodules_b_010(auto&& gsMod) {
    gsMod.def("GridSpecFromSubplotSpec",
              [](const PySubplotSpec& s, uint32_t nrows, uint32_t ncols,
                 const py::kwargs& kw)
                  -> std::shared_ptr<PyGridSpec> {
                  auto nested = s.spec.nested(nrows, ncols);
                  auto setF = [&](const char* k, float& f) {
                      if (kw && kw.contains(k) && !kw[k].is_none())
                          f = kw[k].cast<float>();
                  };
                  setF("left", nested->left); setF("right", nested->right);
                  setF("bottom", nested->bottom); setF("top", nested->top);
                  setF("wspace", nested->wspace);
                  setF("hspace", nested->hspace);
                  if (kw && kw.contains("width_ratios") &&
                      !kw["width_ratios"].is_none())
                      nested->widthRatios = toFloats(kw["width_ratios"]);
                  if (kw && kw.contains("height_ratios") &&
                      !kw["height_ratios"].is_none())
                      nested->heightRatios = toFloats(kw["height_ratios"]);
                  return std::make_shared<PyGridSpec>(
                      PyGridSpec{s.owner, std::move(nested), s.gs});
              },
              py::arg("subplot_spec"), py::arg("nrows"), py::arg("ncols"));
}

} // namespace vpbind
