// Helper module: 12_types_animation
#pragma once
#include "11_units.hpp"
namespace vpbind {
struct PyFFMpegFileWriter : PyFileMovieWriter {};  // FFMpegFileWriter
struct PyImageMagickWriter : PyMovieWriterPipe {}; // ImageMagickWriter
struct PyImageMagickFileWriter : PyFileMovieWriter {}; // ImageMagickFileWriter
struct PyHTMLWriter : PyFileMovieWriter {          // HTMLWriter
    /// mpl HTMLWriter.embed_limit (MB) — frames always embed here.
    double embed_limit = 0.0;
};
/// mpl AbstractMovieWriter.saving context manager.
struct PySavingCtx {
    std::shared_ptr<PyMovieWriter> w;
    py::object fig; std::string outfile; py::object dpi;
};
/// mpl MovieWriter.setup — resolve the figure, create the native
/// writer, and open the output.
inline void movieWriterSetup(PyMovieWriter& s, const py::object& fig,
                           const std::string& outfile,
                           const py::object& dpi) {
    s.fig = fig.cast<std::shared_ptr<PyFigure>>();
    s.outfile = outfile;
    s.dpi = dpi.is_none() ? s.fig->fig().dpi() : dpi.cast<double>();
    auto ext = s.fig->extent();
    s.extW = ext.width; s.extH = ext.height;
    if (s.isHtml) { s.htmlFrames.clear(); return; }
    s.w = encode::createMovieWriter(s.nativeName, outfile);
    if (!s.w)
        throw std::runtime_error(
            std::format("MovieWriter {} unavailable", s.nativeName));
    std::map<std::string, std::string> meta;
    for (auto [k, v] : s.metadata)
        meta[py::str(k).cast<std::string>()] =
            py::str(v).cast<std::string>();
    if (!s.w->open(outfile, ext.width, ext.height, s.fps, meta))
        throw std::runtime_error(
            s.w->error().empty()
                ? std::format("MovieWriter {} failed to open {}",
                              s.nativeName, outfile)
                : s.w->error());
}
/// mpl AbstractMovieWriter.grab_frame — render the figure and append
/// one frame to the output.
inline void movieWriterGrabFrame(PyMovieWriter& s, const py::dict&) {
    if (!s.fig) throw std::runtime_error("MovieWriter is not set up");
    auto* r = s.fig->renderer();
    r->prepare(s.fig->fig());
    r->renderFrame(s.fig->fig());
    auto px = s.fig->backend()->readbackRgba8();
    if (px.empty())
        throw std::runtime_error("MovieWriter: frame readback failed");
    if (s.isHtml) {
        auto enc = encode::createCpuEncoder(encode::ImageFormat::Png);
        auto res = enc->encode(px, s.extW, s.extH);
        if (!res.success)
            throw std::runtime_error("MovieWriter: PNG encode failed");
        s.htmlFrames.push_back(std::move(res.bytes));
        return;
    }
    if (!s.w->writeFrame(px))
        throw std::runtime_error(
            s.w->error().empty() ? "MovieWriter: writeFrame failed"
                                 : s.w->error());
}
inline void movieWriterFinish(PyMovieWriter& s) {
    if (s.isHtml) {
        double fps = s.fps > 0 ? s.fps : 10;
        auto html = encode::jsHtmlFromPngFrames(s.htmlFrames, fps,
                                                s.extW, s.extH);
        std::ofstream out(s.outfile, std::ios::binary);
        out << html;
        return;
    }
    if (s.w && !s.w->finish())
        throw std::runtime_error(
            s.w->error().empty() ? "MovieWriter: finish failed"
                                 : s.w->error());
}
/// mpl MovieWriterRegistry — name → writer class dict with
/// availability filtering.
struct PyWriterRegistry {
    py::dict registered;
};
/// mpl animation.writers singleton storage.
inline PyWriterRegistry& writerReg() {
    static auto* r = new PyWriterRegistry{py::dict()};
    return *r;
}
/// mpl writer.is_available — class has a binary/builtin present.
inline bool writerClassAvailable(const py::object& cls) {
    return cls.attr("isAvailable")().cast<bool>();
}
/// mpl Animation.save's writer resolution: name → class → instance.
inline py::object resolveMovieWriter(const py::object& writer,
                                     const py::object& fps,
                                     const py::object& codec,
                                     const py::object& bitrate,
                                     const py::object& extra_args,
                                     const py::object& metadata,
                                     const py::module_& animMod) {
    if (!py::isinstance<py::str>(writer)) {
        // A MovieWriter instance: fps/codec/etc must all be None.
        if (!fps.is_none() || !codec.is_none() || !bitrate.is_none() ||
            !extra_args.is_none() || !metadata.is_none())
            throw std::runtime_error(
                "Passing in values for arguments fps, codec, bitrate, "
                "extra_args, or metadata is not supported when writer "
                "is an existing MovieWriter instance. These should "
                "instead be passed as arguments when creating the "
                "MovieWriter instance.");
        return writer;
    }
    std::string name = writer.cast<std::string>();
    auto& reg = writerReg().registered;
    py::object cls;
    if (reg.contains(py::str(name)) &&
        writerClassAvailable(reg[py::str(name)])) {
        cls = py::reinterpret_borrow<py::object>(reg[py::str(name)]);
    } else {
        py::module_::import("warnings").attr("warn")(py::str(
            std::format("MovieWriter {} unavailable; using Pillow "
                        "instead.", name)));
        cls = animMod.attr("PillowWriter");
    }
    py::dict kw;
    if (!codec.is_none()) kw["codec"] = codec;
    if (!bitrate.is_none()) kw["bitrate"] = bitrate;
    if (!extra_args.is_none()) kw["extra_args"] = extra_args;
    if (!metadata.is_none()) kw["metadata"] = metadata;
    return cls(fps, **kw);
}
/// mpl Animation.save's frame loop — iterate every anim's
/// new_saved_frame_seq() in lockstep, drawing and grabbing frames
/// through the writer's Python grab_frame (supports subclasses).
/// Returns the number of frames written.
inline size_t animSaveLoop(const std::vector<py::object>& allAnim,
                           const py::object& wobj,
                           const py::object& pcb,
                           const py::dict& savefigKw) {
    for (auto& a : allAnim) a.attr("_init_draw")();
    // mpl: total_frames = sum(_save_count) or None.
    py::object total = py::none();
    {
        size_t sum = 0; bool anyNone = false;
        for (auto& a : allAnim) {
            py::object sc =
                py::getattr(a, "_save_count", py::none());
            if (sc.is_none()) { anyNone = true; break; }
            sum += sc.cast<size_t>();
        }
        if (!anyNone) total = py::cast(sum);
    }
    std::vector<py::object> its;
    for (auto& a : allAnim)
        its.push_back(a.attr("new_saved_frame_seq")());
    size_t frame = 0;
    while (true) {
        std::vector<py::object> datas;
        datas.reserve(its.size());
        bool done = false;
        for (auto& it : its) {
            try {
                datas.push_back(it.attr("__next__")());
            } catch (const py::error_already_set& e) {
                if (!e.matches(PyExc_StopIteration)) throw;
                done = true;
                break;
            }
        }
        if (done) break;
        for (size_t i = 0; i < allAnim.size(); ++i) {
            allAnim[i].attr("_draw_next_frame")(datas[i], false);
            if (!pcb.is_none()) pcb(py::cast(frame), total);
            ++frame;
        }
        wobj.attr("grab_frame")(**savefigKw);
    }
    return frame;
}
/// mpl Animation frame-sequence iteration shared by save/jshtml:
/// collect all framedata of `anim` (bounded by _save_count when set).
inline std::vector<py::object> collectAnimFrames(const py::object& a) {
    std::vector<py::object> out;
    py::object it = a.attr("new_saved_frame_seq")();
    py::object sc = py::getattr(a, "_save_count", py::none());
    size_t cap = sc.is_none() ? 100000 : sc.cast<size_t>();
    while (out.size() < cap) {
        try {
            out.push_back(it.attr("__next__")());
        } catch (const py::error_already_set& e) {
            if (!e.matches(PyExc_StopIteration)) throw;
            break;
        }
    }
    return out;
}
/// Resolve the rendered AnchoredText slot of an AnchoredOffsetbox
/// (index into axes.anchoredTexts()). nullptr when not yet added.
inline plot::AnchoredText*
anchoredTextSlot(const PyAnchoredOffsetbox& b) {
    if (!b.ax || b.atIndex >= b.ax->anchoredTexts().size())
        return nullptr;
    return &b.ax->anchoredTexts()[b.atIndex];
}
/// Flatten an offsetbox child to displayable text (TextArea → its
/// string, VPacker → '\n'-joined, HPacker → ' '-joined when sep>0).
inline std::string flattenOffsetbox(const py::object& o) {
    if (o.is_none()) return {};
    if (py::isinstance<PyTextArea>(o))
        return o.cast<const PyTextArea&>().s;
    if (py::isinstance<PyAnchoredText>(o))
        return flattenOffsetbox(o.cast<const PyAnchoredText&>().txt);
    if (py::isinstance<PyAnchoredOffsetbox>(o))
        return flattenOffsetbox(
            o.cast<const PyAnchoredOffsetbox&>().child);
    if (py::isinstance<PyPacker>(o)) {
        const auto& p = o.cast<const PyPacker&>();
        const std::string sep = p.vertical ? "\n"
                                           : (p.sep > 0 ? " " : "");
        std::string out;
        for (auto c : p.children) {
            if (!out.empty()) out += sep;
            out += flattenOffsetbox(c.cast<py::object>());
        }
        return out;
    }
    if (py::isinstance<py::str>(o)) return o.cast<std::string>();
    return {};
}
/// First font found walking the offsetbox child tree (mpl `prop=`
/// cascade: AnchoredOffsetbox.prop propagates to TextArea children).
inline std::optional<plot::FontProperties>
offsetboxFont(const py::object& o) {
    if (o.is_none()) return std::nullopt;
    if (py::isinstance<PyTextArea>(o))
        return o.cast<const PyTextArea&>().font;
    if (py::isinstance<PyAnchoredOffsetbox>(o))
        return offsetboxFont(o.cast<const PyAnchoredOffsetbox&>().child);
    if (py::isinstance<PyPacker>(o))
        for (auto c : o.cast<const PyPacker&>().children)
            if (auto f = offsetboxFont(c.cast<py::object>())) return f;
    return std::nullopt;
}
/// mpl cbook.GrouperView — read-only view over a shared-axis group
/// (get_shared_x_axes / get_shared_y_axes).
struct PyGrouperView {
    std::shared_ptr<PyFigure> owner;
    plot::Axes* ax = nullptr;
    bool xaxis = true;
    [[nodiscard]] const std::vector<plot::Axes*>& group() const {
        return xaxis ? ax->sharedX() : ax->sharedY();
    }
};
/// mpl `_XYPair` view over Axes::stickyEdges (x/y get or set).
struct PyStickyEdges {
    std::shared_ptr<PyFigure> owner;
    std::shared_ptr<plot::StickyEdges> e =
        std::make_shared<plot::StickyEdges>();
};
// ── mpl matplotlib.tri support ─────────────────────────────────────────

/// mpl Triangulation — x, y, triangle index triples, optional mask.
struct PyTriangulation {
    std::vector<float> x, y;
    std::vector<plot::Triangle> tris;
    std::vector<char> mask;  // empty → no mask
    bool isDelaunay = false;

    /// Triangles with masked entries removed (mpl get_masked_triangles).
    [[nodiscard]] std::vector<plot::Triangle> maskedTris() const {
        if (mask.empty()) return tris;
        std::vector<plot::Triangle> out;
        for (size_t i = 0; i < tris.size(); ++i)
            if (!mask[i]) out.push_back(tris[i]);
        return out;
    }

    /// mpl edges — each unmasked edge once, (nedges, 2).
    [[nodiscard]] std::vector<std::pair<uint32_t, uint32_t>>
    edges() const {
        std::set<std::pair<uint32_t, uint32_t>> seen;
        for (auto& t : maskedTris()) {
            const uint32_t v[3] = {t.a, t.b, t.c};
            for (int k = 0; k < 3; ++k) {
                auto p = std::minmax(v[k], v[(k + 1) % 3]);
                seen.insert({p.first, p.second});
            }
        }
        return {seen.begin(), seen.end()};
    }

    /// mpl neighbors — neighbors[i][j] is the triangle sharing the edge
    /// (tri[i][j] → tri[i][(j+1)%3]), or -1 on the border.
    [[nodiscard]] std::vector<std::array<int32_t, 3>>
    neighbors() const {
        auto ts = maskedTris();
        std::map<std::pair<uint32_t, uint32_t>, size_t> edgeTri;
        std::vector<std::array<int32_t, 3>> out(
            ts.size(), {-1, -1, -1});
        for (size_t i = 0; i < ts.size(); ++i) {
            const uint32_t v[3] = {ts[i].a, ts[i].b, ts[i].c};
            for (int k = 0; k < 3; ++k) {
                auto key = std::minmax(v[k], v[(k + 1) % 3]);
                auto [it, fresh] = edgeTri.emplace(key, i);
                if (fresh) continue;
                auto& other = ts[it->second];
                const uint32_t ov[3] = {other.a, other.b, other.c};
                for (int j = 0; j < 3; ++j)
                    if (std::minmax(ov[j], ov[(j + 1) % 3]) == key)
                        out[it->second][j] = int32_t(i);
                out[i][k] = int32_t(it->second);
            }
        }
        return out;
    }

    /// Brute-force trifinder: index of the unmasked triangle containing
    /// (px, py), or -1.
    [[nodiscard]] int find(float px, float py) const {
        auto ts = maskedTris();
        for (size_t i = 0; i < ts.size(); ++i) {
            auto& t = ts[i];
            float ax = x[t.a], ay = y[t.a];
            float bx = x[t.b], by = y[t.b];
            float cx = x[t.c], cy = y[t.c];
            float d1 = (px - bx) * (ay - by) - (ax - bx) * (py - by);
            float d2 = (px - cx) * (by - cy) - (bx - cx) * (py - cy);
            float d3 = (px - ax) * (cy - ay) - (cx - ax) * (py - ay);
            bool neg = d1 < 0 || d2 < 0 || d3 < 0;
            bool pos = d1 > 0 || d2 > 0 || d3 > 0;
            if (!(neg && pos)) return int(i);
        }
        return -1;
    }
};
/// mpl TriFinder — __call__(x, y) → triangle index (-1 outside).
struct PyTrapezoidMapTriFinder {
    std::shared_ptr<PyTriangulation> tri;
};
} // namespace vpbind
