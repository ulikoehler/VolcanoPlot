// animation bindings — generated part 03
#pragma once
#include "../common.hpp"
namespace vpbind {
inline void animation_016(py::class_<PyWriterRegistry,
                   std::shared_ptr<PyWriterRegistry>>& cls_animation_13) {
    cls_animation_13.def(py::init<>());
    cls_animation_13.def("register",
             [](PyWriterRegistry& r, const std::string& name) {
                 // mpl: decorator — returns wrapper(cls).
                 return py::cpp_function(
                     [&r, name](const py::object& cls) {
                         r.registered[py::str(name)] = cls;
                         return cls;
                     });
             },
             py::arg("name"));
    cls_animation_13.def("is_available",
             [](PyWriterRegistry& r, const std::string& name) {
                 if (!r.registered.contains(py::str(name)))
                     return false;
                 return writerClassAvailable(
                     r.registered[py::str(name)]);
             },
             py::arg("name"));
    cls_animation_13.def("__iter__",
             [](PyWriterRegistry& r) {
                 py::list avail;
                 for (auto [k, v] : r.registered)
                     if (writerClassAvailable(
                             py::reinterpret_borrow<py::object>(v)))
                         avail.append(k);
                 return py::iter(avail);
             });
    cls_animation_13.def("list",
             [](PyWriterRegistry& r) {
                 py::list avail;
                 for (auto [k, v] : r.registered)
                     if (writerClassAvailable(
                             py::reinterpret_borrow<py::object>(v)))
                         avail.append(k);
                 return avail;
             });
    cls_animation_13.def("__getitem__",
             [](PyWriterRegistry& r, const std::string& name) {
                 if (!r.registered.contains(py::str(name)) ||
                     !writerClassAvailable(
                         r.registered[py::str(name)]))
                     throw std::runtime_error(std::format(
                         "Requested MovieWriter ({}) not available",
                         name));
                 return py::reinterpret_borrow<py::object>(
                     r.registered[py::str(name)]);
             },
             py::arg("name"));
    cls_animation_13.def("ensure_not_dirty", [](PyWriterRegistry&) {});
}

inline void animation_017(auto&& am) {
    {
        auto reg = std::shared_ptr<PyWriterRegistry>(
            &writerReg(), [](PyWriterRegistry*) {});
        auto& d = writerReg().registered;
        d[py::str("pillow")] = am.attr("PillowWriter");
        d[py::str("ffmpeg")] = am.attr("FFMpegWriter");
        d[py::str("ffmpeg_file")] = am.attr("FFMpegFileWriter");
        d[py::str("imagemagick")] =
            am.attr("ImageMagickWriter");
        d[py::str("imagemagick_file")] =
            am.attr("ImageMagickFileWriter");
        d[py::str("html")] = am.attr("HTMLWriter");
        am.attr("writers") = py::cast(reg);
    }
}

inline void animation_018(py::module_& m) {
    auto am = m.def_submodule("animation");
    animation_001(am);
    // ── mpl Animation ─────────────────────────────────────────
    auto animCls =
        py::class_<PyAnimation, std::shared_ptr<PyAnimation>>(
            am, "Animation");
    animation_002(am, animCls);
    auto cls_animation_1 = py::class_<PyTimedAnimation, PyAnimation,
               std::shared_ptr<PyTimedAnimation>>(am,
                                                  "TimedAnimation");
    // ── mpl TimedAnimation ────────────────────────────────────
    animation_003(cls_animation_1);
    auto cls_animation_2 = py::class_<PyArtistAnimation, PyTimedAnimation,
               std::shared_ptr<PyArtistAnimation>>(
        am, "ArtistAnimation");
    // ── mpl ArtistAnimation ───────────────────────────────────
    animation_004(cls_animation_2);
    auto cls_animation_3 = py::class_<PyFuncAnimation, PyTimedAnimation,
               std::shared_ptr<PyFuncAnimation>>(am, "FuncAnimation");
    // ── mpl FuncAnimation ─────────────────────────────────────
    animation_005(cls_animation_3);
    // FuncAnimation needs _save_count visible on the class for
    // getattr probes in the save loop (bound as readwrite above).

    // ── mpl writer hierarchy ──────────────────────────────────
    auto writerInit =
        [](const py::object& fps, const py::object& codec,
           const py::object& bitrate, const py::object& extra_args,
           const py::object& metadata,
           const std::string& nativeName, bool isHtml,
           const char* frameFormat) {
            auto w = std::make_shared<PyMovieWriter>();
            w->fps = fps.is_none() ? 5.0 : fps.cast<double>();
            w->codec = codec;
            w->bitrate = bitrate;
            w->extra_args = extra_args;
            w->metadata =
                metadata.is_none() ? py::dict()
                                   : py::dict(metadata);
            w->nativeName = nativeName;
            w->isHtml = isHtml;
            w->frame_format = py::str(frameFormat);
            return w;
        };
    auto amw =
        py::class_<PyMovieWriter, std::shared_ptr<PyMovieWriter>>(
            am, "AbstractMovieWriter");
    animation_006(amw);
    auto cls_animation_4 = py::class_<PySavingCtx>(am, "_WriterSavingCtx");
    animation_007(cls_animation_4);
    // mpl MovieWriter — abstract pipe base; direct instantiation
    // raises (subclasses bind their own ctor).
    auto mkWriter = [](const py::object& fps,
                       const py::object& codec,
                       const py::object& bitrate,
                       const py::object& extra_args,
                       const py::object& metadata,
                       const std::string& nativeName, bool isHtml,
                       const char* frameFormat, auto factory) {
        auto w = factory();
        w->fps = fps.is_none() ? 5.0 : fps.cast<double>();
        w->codec = codec;
        w->bitrate = bitrate;
        w->extra_args = extra_args;
        w->metadata = metadata.is_none() ? py::dict()
                                         : py::dict(metadata);
        w->nativeName = nativeName;
        w->isHtml = isHtml;
        w->frame_format = py::str(frameFormat);
        return w;
    };
    auto cls_animation_5 = py::class_<PyMovieWriterPipe, PyMovieWriter,
               std::shared_ptr<PyMovieWriterPipe>>(am, "MovieWriter");
    animation_008(cls_animation_5);
    auto cls_animation_6 = py::class_<PyFileMovieWriter, PyMovieWriterPipe,
               std::shared_ptr<PyFileMovieWriter>>(am,
                                                  "FileMovieWriter");
    animation_009(cls_animation_6);
    auto cls_animation_7 = py::class_<PyPillowWriter, PyMovieWriter,
               std::shared_ptr<PyPillowWriter>>(am, "PillowWriter");
    animation_010(cls_animation_7, mkWriter);
    auto cls_animation_8 = py::class_<PyFFMpegWriter, PyMovieWriterPipe,
               std::shared_ptr<PyFFMpegWriter>>(am, "FFMpegWriter");
    animation_011(cls_animation_8, mkWriter);
    auto cls_animation_9 = py::class_<PyFFMpegFileWriter, PyFileMovieWriter,
               std::shared_ptr<PyFFMpegFileWriter>>(
        am, "FFMpegFileWriter");
    animation_012(cls_animation_9, mkWriter);
    auto cls_animation_10 = py::class_<PyImageMagickWriter, PyMovieWriterPipe,
               std::shared_ptr<PyImageMagickWriter>>(
        am, "ImageMagickWriter");
    animation_013(cls_animation_10, mkWriter);
    auto cls_animation_11 = py::class_<PyImageMagickFileWriter, PyFileMovieWriter,
               std::shared_ptr<PyImageMagickFileWriter>>(
        am, "ImageMagickFileWriter");
    animation_014(cls_animation_11, mkWriter);
    auto cls_animation_12 = py::class_<PyHTMLWriter, PyFileMovieWriter,
               std::shared_ptr<PyHTMLWriter>>(am, "HTMLWriter");
    animation_015(cls_animation_12, mkWriter);
    auto cls_animation_13 = py::class_<PyWriterRegistry,
               std::shared_ptr<PyWriterRegistry>>(
        am, "MovieWriterRegistry");
    // mpl animation.writers — MovieWriterRegistry singleton.
    animation_016(cls_animation_13);
    animation_017(am);
}

} // namespace vpbind
