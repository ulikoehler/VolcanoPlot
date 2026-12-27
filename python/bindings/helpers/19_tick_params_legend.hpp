// Helper module: 19_tick_params_legend
#pragma once
#include "18_axes_ticks.hpp"
namespace vpbind {
/// mpl savefig kwargs → SaveOptions. `dpi='figure'` resolves to the
/// figure's dpi; facecolor/edgecolor 'auto' → unset (figure's own).
inline encode::SaveOptions makeSaveOptions(
        const plot::Figure& fig, const py::object& transparent,
        const py::object& dpi, const py::object& format,
        const py::object& metadata, const py::object& bboxInches,
        float padInches, const py::object& facecolor,
        const py::object& edgecolor, const py::kwargs& kw) {
    encode::SaveOptions o;
    o.dpi = fig.style().dpi;
    if (!transparent.is_none())
        o.transparent = transparent.cast<bool>();
    if (!dpi.is_none()) {
        if (py::isinstance<py::str>(dpi)) {
            if (dpi.cast<std::string>() != "figure")
                throw py::type_error("dpi must be a number or 'figure'");
        } else {
            o.dpi = dpi.cast<float>();
        }
    }
    if (!format.is_none()) {
        std::string f = format.cast<std::string>();
        static const std::map<std::string, encode::ImageFormat> fmts = {
            {"png", encode::ImageFormat::Png},
            {"webp", encode::ImageFormat::Webp},
            {"bmp", encode::ImageFormat::Bmp},
            {"raw", encode::ImageFormat::Raw},
            {"rgba", encode::ImageFormat::Raw},
            {"jpg", encode::ImageFormat::Jpeg},
            {"jpeg", encode::ImageFormat::Jpeg},
            {"tif", encode::ImageFormat::Tiff},
            {"tiff", encode::ImageFormat::Tiff},
            {"pdf", encode::ImageFormat::Pdf},
            {"svg", encode::ImageFormat::Svg},
            {"svgz", encode::ImageFormat::Svg},
            {"eps", encode::ImageFormat::Eps},
            {"ps", encode::ImageFormat::Eps},
            {"pgf", encode::ImageFormat::Pgf},
        };
        auto it = fmts.find(f);
        if (it == fmts.end())
            throw py::value_error(
                std::format("unknown savefig format '{}'", f));
        o.format = it->second;
    }
    if (!metadata.is_none())
        for (auto item : py::reinterpret_borrow<py::dict>(metadata))
            o.metadata[item.first.cast<std::string>()] =
                py::str(item.second).cast<std::string>();
    if (!bboxInches.is_none()) {
        if (!py::isinstance<py::str>(bboxInches) ||
            bboxInches.cast<std::string>() != "tight")
            throw py::type_error(
                "bbox_inches must be 'tight' or None");
        o.tight = true;
    }
    o.padInches = padInches;
    auto colorKw = [](const py::object& c)
        -> std::optional<std::array<float, 4>> {
        if (c.is_none()) return std::nullopt;
        if (py::isinstance<py::str>(c) &&
            c.cast<std::string>() == "auto")
            return std::nullopt;
        auto col = parseColor(c);
        return std::array{col.r, col.g, col.b, col.a};
    };
    o.facecolor = colorKw(facecolor);
    o.edgecolor = colorKw(edgecolor);
    for (auto item : kw) {
        std::string k = item.first.cast<std::string>();
        if (k == "quality")
            o.quality = py::reinterpret_borrow<py::object>(item.second)
                            .cast<int>();
        else if (k == "backend") { /* mpl backend= — ignored */ }
        else
            throw py::type_error(
                std::format("unexpected savefig keyword '{}'", k));
    }
    return o;
}
/// mpl savefig fname handling: str path, os.PathLike (__fspath__), or
/// a binary file-like object. File-like targets are rendered to a
/// temporary file and the encoded bytes are written back through the
/// object's write() — matching mpl, which streams the encoder output
/// into any object with a write method.
inline bool savefigDispatch(const std::shared_ptr<PyFigure>& f,
                     const py::object& fname,
                     const encode::SaveOptions& opts) {
    if (py::isinstance<py::str>(fname))
        return f->savefig(fname.cast<std::string>(), opts);
    if (py::hasattr(fname, "__fspath__")) {
        py::object sp = fname.attr("__fspath__")();
        if (!py::isinstance<py::str>(sp))
            throw py::type_error(
                "savefig fname: __fspath__() must return str");
        return f->savefig(sp.cast<std::string>(), opts);
    }
    if (py::hasattr(fname, "write")) {
        namespace fs = std::filesystem;
        // The encoder infers the output format from the temp file's
        // extension when no explicit format override is set (mpl
        // defaults to png for extensionless file objects).
        static const char* exts[] = {"png", "webp", "bmp", "raw", "jpeg",
                                     "tiff", "pdf", "svg", "eps", "pgf"};
        const char* ext = "png";
        if (opts.format)
            ext = exts[static_cast<int>(*opts.format)];
        static std::atomic<uint64_t> counter{0};
        fs::path tmp =
            fs::temp_directory_path() /
            std::format("volcanoplot-savefig-{}-{}-{}.{}",
                        ::getpid(),
                        reinterpret_cast<uintptr_t>(f.get()),
                        counter.fetch_add(1), ext);
        bool ok = f->savefig(tmp.string(), opts);
        if (!ok) {
            std::error_code ec;
            fs::remove(tmp, ec);
            return false;
        }
        std::ifstream in(tmp, std::ios::binary);
        std::string bytes((std::istreambuf_iterator<char>(in)),
                          std::istreambuf_iterator<char>());
        in.close();
        std::error_code ec;
        fs::remove(tmp, ec);
        fname.attr("write")(py::bytes(bytes));
        return true;
    }
    throw py::type_error(
        "savefig fname must be a str, os.PathLike or binary file-like "
        "object");
}
/// Parse flexible variant specs: a path string / PathLike / dict, or a
/// sequence of those. Dict keys: path|fname, format, scale, width, height,
/// filter, quality, compression_level, backend, metadata.
inline std::vector<encode::SaveVariant> parseVariantSpecs(
        const py::object& variantsObj) {
    static const std::map<std::string, encode::ImageFormat> fmts = {
        {"png", encode::ImageFormat::Png},
        {"webp", encode::ImageFormat::Webp},
        {"bmp", encode::ImageFormat::Bmp},
        {"raw", encode::ImageFormat::Raw},
        {"rgba", encode::ImageFormat::Raw},
        {"jpg", encode::ImageFormat::Jpeg},
        {"jpeg", encode::ImageFormat::Jpeg},
        {"tif", encode::ImageFormat::Tiff},
        {"tiff", encode::ImageFormat::Tiff},
        {"pdf", encode::ImageFormat::Pdf},
        {"svg", encode::ImageFormat::Svg},
        {"svgz", encode::ImageFormat::Svg},
        {"eps", encode::ImageFormat::Eps},
        {"ps", encode::ImageFormat::Eps},
        {"pgf", encode::ImageFormat::Pgf},
    };
    auto pathOf = [](const py::object& o) -> std::filesystem::path {
        if (py::isinstance<py::str>(o))
            return o.cast<std::string>();
        if (py::hasattr(o, "__fspath__")) {
            py::object sp = o.attr("__fspath__")();
            if (!py::isinstance<py::str>(sp))
                throw py::type_error("variant path __fspath__() must return str");
            return sp.cast<std::string>();
        }
        throw py::type_error("variant path must be a string or PathLike");
    };
    auto parseOne = [&](const py::object& item) -> encode::SaveVariant {
        encode::SaveVariant v;
        if (py::isinstance<py::str>(item) ||
            py::hasattr(item, "__fspath__")) {
            v.path = pathOf(item);
            return v;
        }
        if (!py::isinstance<py::dict>(item))
            throw py::type_error(
                "variant must be a path string, PathLike, or dict");
        auto d = py::reinterpret_borrow<py::dict>(item);
        auto has = [&](const char* k) { return d.contains(k); };
        py::object pathObj = py::none();
        if (has("path")) pathObj = d["path"].cast<py::object>();
        else if (has("fname")) pathObj = d["fname"].cast<py::object>();
        if (pathObj.is_none())
            throw py::value_error("variant dict requires 'path' (or 'fname')");
        v.path = pathOf(pathObj);
        if (has("format")) {
            std::string f = d["format"].cast<std::string>();
            for (char& c : f)
                c = char(std::tolower(static_cast<unsigned char>(c)));
            auto it = fmts.find(f);
            if (it == fmts.end())
                throw py::value_error(
                    std::format("unknown variant format '{}'", f));
            v.format = it->second;
        }
        if (has("scale")) v.scale = d["scale"].cast<float>();
        if (has("width")) v.width = d["width"].cast<uint32_t>();
        if (has("height")) v.height = d["height"].cast<uint32_t>();
        if (has("filter")) {
            auto f = encode::resizeFilterFromString(
                d["filter"].cast<std::string>());
            if (!f)
                throw py::value_error(std::format(
                    "unknown resize filter '{}'",
                    d["filter"].cast<std::string>()));
            v.filter = *f;
        }
        if (has("quality")) v.quality = d["quality"].cast<int>();
        if (has("compression_level"))
            v.compressionLevel = d["compression_level"].cast<int>();
        else if (has("compressionLevel"))
            v.compressionLevel = d["compressionLevel"].cast<int>();
        if (has("backend")) {
            auto b = encode::variantBackendFromString(
                d["backend"].cast<std::string>());
            if (!b)
                throw py::value_error(std::format(
                    "unknown variant backend '{}'",
                    d["backend"].cast<std::string>()));
            v.backend = *b;
        }
        if (has("metadata")) {
            for (auto kv : py::reinterpret_borrow<py::dict>(d["metadata"]))
                v.metadata[kv.first.cast<std::string>()] =
                    py::str(kv.second).cast<std::string>();
        }
        for (auto kv : d) {
            std::string k = kv.first.cast<std::string>();
            if (k == "path" || k == "fname" || k == "format" ||
                k == "scale" || k == "width" || k == "height" ||
                k == "filter" || k == "quality" ||
                k == "compression_level" || k == "compressionLevel" ||
                k == "backend" || k == "metadata")
                continue;
            throw py::type_error(
                std::format("unexpected variant key '{}'", k));
        }
        return v;
    };
    std::vector<encode::SaveVariant> out;
    if (py::isinstance<py::str>(variantsObj) ||
        py::isinstance<py::dict>(variantsObj) ||
        py::hasattr(variantsObj, "__fspath__")) {
        out.push_back(parseOne(variantsObj));
    } else if (py::isinstance<py::sequence>(variantsObj)) {
        for (auto item : py::cast<py::sequence>(variantsObj))
            out.push_back(parseOne(item.cast<py::object>()));
    } else {
        throw py::type_error(
            "variants must be a path, dict, or sequence of those");
    }
    return out;
}

inline py::list variantResultsToList(
        const std::vector<encode::VariantResult>& results) {
    py::list out;
    for (const auto& r : results) {
        py::dict d;
        d["path"] = r.path.string();
        d["ok"] = r.success;
        d["width"] = r.width;
        d["height"] = r.height;
        d["bytes"] = r.bytes;
        d["used_gpu"] = r.usedGpu;
        if (r.data.empty()) d["data"] = py::none();
        else d["data"] = py::bytes(
            reinterpret_cast<const char*>(r.data.data()),
            py::ssize_t(r.data.size()));
        if (r.error.empty()) d["error"] = py::none();
        else d["error"] = r.error;
        out.append(std::move(d));
    }
    return out;
}

/// mpl cycler(): build a Cycler from keyword sequences —
/// cycler(color=['r','b'], lw=[1,2]) is the outer product, mpl-style.
inline plot::Cycler makeCycler(const py::args& args, const py::kwargs& kw) {
    plot::Cycler out;
    auto combine = [&](const plot::Cycler& c) {
        out = out.empty() ? c : out * c;
    };
    auto handleKey = [&](const char* key, const py::object& seq) {
        std::string k(key);
        if (k == "color" || k == "c" || k == "facecolor" || k == "fc") {
            std::vector<plot::Color> cols;
            for (auto v : py::cast<py::sequence>(seq))
                cols.push_back(parseColor(v.cast<py::object>()));
            combine(plot::Cycler::ofColors(std::move(cols)));
        } else if (k == "linestyle" || k == "ls") {
            std::vector<plot::LineStyle> lss;
            for (auto v : py::cast<py::sequence>(seq)) {
                auto ls = plot::lineStyleFromString(
                    v.cast<std::string>());
                if (!ls)
                    throw std::invalid_argument(
                        "unrecognized linestyle in cycler");
                lss.push_back(*ls);
            }
            combine(plot::Cycler::ofLineStyles(std::move(lss)));
        } else if (k == "linewidth" || k == "lw") {
            std::vector<float> lws;
            for (auto v : py::cast<py::sequence>(seq))
                lws.push_back(v.cast<float>());
            combine(plot::Cycler::ofLineWidths(std::move(lws)));
        } else if (k == "marker") {
            std::vector<plot::MarkerStyle> ms;
            for (auto v : py::cast<py::sequence>(seq)) {
                auto s = v.cast<std::string>();
                auto m = s.size() == 1
                             ? plot::markerFromChar(s[0])
                             : std::nullopt;
                if (!m)
                    throw std::invalid_argument(
                        "unrecognized marker in cycler");
                ms.push_back(*m);
            }
            combine(plot::Cycler::ofMarkers(std::move(ms)));
        } else {
            throw std::invalid_argument(std::format(
                "cycler: unsupported key '{}'", k));
        }
    };
    for (auto item : kw) handleKey(item.first.cast<std::string>().c_str(),
                                   item.second.cast<py::object>());
    for (auto a : args) {
        if (py::isinstance<plot::Cycler>(a)) {
            combine(a.cast<plot::Cycler>());
            continue;
        }
        if (py::isinstance<py::tuple>(a) && a.cast<py::tuple>().size() == 2) {
            auto t = a.cast<py::tuple>();
            handleKey(t[0].cast<std::string>().c_str(),
                      t[1].cast<py::object>());
            continue;
        }
        throw std::invalid_argument(
            "cycler: expected cycler or (key, values) pair");
    }
    return out;
}
/// Figure extent in pixels (backend extent → plot Extent2D).
inline plot::Extent2D figExtentPx(const std::shared_ptr<PyFigure>& f) {
    auto e = f->backend()->extent();
    return {e.width, e.height};
}
/// Canvas pixel rect of an axes (running layout if needed).
inline plot::Rect2D axesRectPx(PyAxes& a) {
    a.owner->fig().layout(figExtentPx(a.owner));
    return a.ax->rect;
}
/// mpl ConnectionPatch / Shadow: resolve coordinate-space endpoints
/// and points-space offsets into the spec's data-coordinate path at
/// add_patch time (axes state is only known then).
inline void resolvePatchPlacement(PyAxes& a, PyPatch& p) {
    const float dpi = a.ax->figure() ? a.ax->figure()->dpi() : 100.0f;
    auto rect = axesRectPx(a);
    auto xl = a.ax->xlim(), yl = a.ax->ylim();
    float xs = rect.width  > 0 ? (xl.max - xl.min) / rect.width  : 0.0f;
    float ys = rect.height > 0 ? (yl.max - yl.min) / rect.height : 0.0f;

    if (p.ptOffset) {
        // mpl Shadow: ox/oy are in points, scaled by dpi/72 to pixels.
        float dx = p.ptOffset->first  * dpi / 72.0f * xs;
        float dy = p.ptOffset->second * dpi / 72.0f * ys;
        for (auto& v : p.spec.path.vertices) { v.x += dx; v.y += dy; }
        p.ptOffset.reset();
    }
    if (p.conn) {
        auto& c = *p.conn;
        auto resolve = [&](plot::Point2D q,
                           const std::string& cs) -> plot::Point2D {
            if (cs == "data") return q;
            auto e = figExtentPx(a.owner);
            float fx = 0.0f, fy = 0.0f;  // resolved axes fraction
            if (cs == "axes fraction") {
                fx = q.x; fy = q.y;
            } else if (cs == "axes pixels") {
                fx = q.x / rect.width;  fy = q.y / rect.height;
            } else if (cs == "axes points") {
                fx = q.x * dpi / 72.0f / rect.width;
                fy = q.y * dpi / 72.0f / rect.height;
            } else if (cs == "figure fraction") {
                fx = (q.x * e.width  - rect.x) / rect.width;
                fy = (q.y * e.height - rect.y) / rect.height;
            } else if (cs == "figure pixels") {
                fx = (q.x - rect.x) / rect.width;
                fy = (q.y - rect.y) / rect.height;
            } else if (cs == "figure points") {
                fx = (q.x * dpi / 72.0f - rect.x) / rect.width;
                fy = (q.y * dpi / 72.0f - rect.y) / rect.height;
            } else {
                // 'offset points' and unknown systems: treat as data.
                return q;
            }
            return {xl.min + fx * (xl.max - xl.min),
                    yl.min + fy * (yl.max - yl.min)};
        };
        plot::Point2D A = resolve(c.a, c.coordsA);
        plot::Point2D B = resolve(c.b, c.coordsB);
        // Points-space → data-space conversion along the connector.
        const float pt2data =
            dpi / 72.0f * std::hypot(xs, ys) / std::sqrt(2.0f);
        float len = std::hypot(B.x - A.x, B.y - A.y);
        if (len > 0) {
            // shrinkA/shrinkB shorten the connector in points.
            float ux = (B.x - A.x) / len, uy = (B.y - A.y) / len;
            A.x += ux * c.shrinkA * pt2data;
            A.y += uy * c.shrinkA * pt2data;
            B.x -= ux * c.shrinkB * pt2data;
            B.y -= uy * c.shrinkB * pt2data;
        }
        float hw = c.headWidth >= 0 ? c.headWidth
                                  : 0.2f * c.mutationScale;
        float hl = c.headLen   >= 0 ? c.headLen
                                  : 0.4f * c.mutationScale;
        p.spec = plot::patch::FancyArrowPatch(A, B,
                                              hw * pt2data,
                                              hl * pt2data);
        p.conn.reset();
    }
}
/// mpl patch kwargs: color (face+edge), facecolor/fc, edgecolor/ec,
/// linewidth/lw, linestyle/ls, alpha, hatch, fill, label.
inline void applyPatchStyle(plot::Patch& p, const py::kwargs& kw) {
    auto get = [&](const char* k, const char* alt = nullptr)
        -> py::object {
        if (kw.contains(k)) return kw[k].cast<py::object>();
        if (alt && kw.contains(alt)) return kw[alt].cast<py::object>();
        return py::none();
    };
    auto& s = p.style;
    if (auto c = get("color"); !c.is_none())
        s.face = s.edge = parseColor(c);
    if (auto c = get("facecolor", "fc"); !c.is_none())
        s.face = parseColor(c);
    if (auto c = get("edgecolor", "ec"); !c.is_none())
        s.edge = parseColor(c);
    if (auto v = get("linewidth", "lw"); !v.is_none())
        s.lineWidth = v.cast<float>();
    if (auto v = get("linestyle", "ls"); !v.is_none()) {
        auto ls = plot::lineStyleFromString(v.cast<std::string>());
        if (!ls) throw std::invalid_argument("unrecognized linestyle spec");
        s.lineStyle = *ls;
    }
    if (auto v = get("hatch"); !v.is_none())
        s.hatch = v.cast<std::string>();
    if (auto v = get("alpha"); !v.is_none()) {
        float al = v.cast<float>();
        s.face.a *= al; s.edge.a *= al;
    }
    if (auto v = get("fill"); !v.is_none() && !v.cast<bool>())
        s.face.a = 0;
}
/// mpl Collection kwargs: facecolors/fc, edgecolors/ec, linewidths/lw,
/// linestyle/ls, hatch, label.
inline void applyCollStyle(plot::Collection& c, const py::kwargs& kw) {
    auto get = [&](const char* k, const char* alt = nullptr)
        -> py::object {
        if (kw.contains(k)) return kw[k].cast<py::object>();
        if (alt && kw.contains(alt)) return kw[alt].cast<py::object>();
        return py::none();
    };
    if (auto v = get("facecolors", "fc"); !v.is_none()) {
        if (py::isinstance<py::str>(v)) c.faceColors = {parseColor(v)};
        else for (auto item : v.cast<py::sequence>())
            c.faceColors.push_back(parseColor(item.cast<py::object>()));
    }
    if (auto v = get("edgecolors", "ec"); !v.is_none()) {
        if (py::isinstance<py::str>(v)) c.edgeColors = {parseColor(v)};
        else for (auto item : v.cast<py::sequence>())
            c.edgeColors.push_back(parseColor(item.cast<py::object>()));
    }
    if (auto v = get("linewidths", "lw"); !v.is_none()) {
        if (py::isinstance<py::sequence>(v))
            c.lineWidths = v.cast<std::vector<float>>();
        else c.lineWidths = {v.cast<float>()};
    }
    if (auto v = get("linestyle", "ls"); !v.is_none()) {
        auto ls = plot::lineStyleFromString(v.cast<std::string>());
        if (!ls) throw std::invalid_argument("unrecognized linestyle spec");
        c.lineStyle = *ls;
    }
    if (auto v = get("hatch"); !v.is_none())
        c.hatch = v.cast<std::string>();
    if (auto v = get("label"); !v.is_none())
        c.label_ = v.cast<std::string>();
}
} // namespace vpbind
