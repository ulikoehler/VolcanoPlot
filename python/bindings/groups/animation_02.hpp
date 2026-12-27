// animation bindings — generated part 02
#pragma once
#include "../common.hpp"
namespace vpbind {
inline void animation_005(py::class_<PyFuncAnimation, PyTimedAnimation,
                   std::shared_ptr<PyFuncAnimation>>& cls_animation_3) {
    cls_animation_3.def(py::init([](const py::object& fig,
                         const py::object& func,
                         const py::object& frames,
                         const py::object& init_func,
                         const py::object& fargs,
                         const py::object& save_count,
                         bool cache_frame_data,
                         int interval, int repeat_delay,
                         bool repeat,
                         const py::object& event_source,
                         bool blit) {
                 auto a = std::make_shared<PyFuncAnimation>();
                 a->fig = fig.cast<std::shared_ptr<PyFigure>>();
                 a->func = func;
                 a->init_func = init_func;
                 a->args = fargs.is_none()
                               ? py::tuple()
                               : py::tuple(fargs);
                 a->interval = interval;
                 a->repeat_delay = repeat_delay;
                 a->repeat = repeat;
                 a->blit = blit;
                 a->event_source = event_source;
                 a->cache_frame_data = cache_frame_data;
                 a->save_count = save_count;
                 // mpl frames resolution → _iter_gen.
                 if (frames.is_none()) {
                     a->iter_gen = py::module_::import("itertools")
                                       .attr("count");
                 } else if (py::hasattr(frames, "__call__")) {
                     a->iter_gen = frames;
                 } else if (py::hasattr(frames, "__iter__")) {
                     if (py::hasattr(frames, "__len__"))
                         a->save_count =
                             py::cast(py::len(frames));
                     // mpl tees repeat-mode iterables so repeat
                     // draws get fresh iterators.
                     a->iter_gen = py::cpp_function(
                         [frames]() { return py::iter(frames); });
                 } else {
                     size_t n = frames.cast<size_t>();
                     a->save_count = py::cast(n);
                     a->iter_gen = py::cpp_function([n] {
                         return py::iter(
                             py::module_::import("builtins")
                                 .attr("range")(n));
                     });
                 }
                 a->frame_seq =
                     py::cast(a).attr("new_frame_seq")();
                 return a;
             }),
             py::arg("fig"), py::arg("func"),
             py::arg("frames") = py::none(),
             py::arg("init_func") = py::none(),
             py::arg("fargs") = py::none(),
             py::arg("save_count") = py::none(),
             py::arg("cache_frame_data") = true,
             py::arg("interval") = 200,
             py::arg("repeat_delay") = 0, py::arg("repeat") = true,
             py::arg("event_source") = py::none(),
             py::arg("blit") = false);
    cls_animation_3.def_readwrite("_func", &PyFuncAnimation::func);
    cls_animation_3.def_readwrite("_init_func", &PyFuncAnimation::init_func);
    cls_animation_3.def_readwrite("_args", &PyFuncAnimation::args);
    cls_animation_3.def_readwrite("_iter_gen", &PyFuncAnimation::iter_gen);
    cls_animation_3.def_readwrite("_save_count",
                       &PyFuncAnimation::save_count);
    cls_animation_3.def_readwrite("_save_seq", &PyFuncAnimation::save_seq);
    cls_animation_3.def_readwrite("_cache_frame_data",
                       &PyFuncAnimation::cache_frame_data);
    cls_animation_3.def("new_frame_seq",
             [](PyFuncAnimation& s) { return s.iter_gen(); });
    cls_animation_3.def("new_saved_frame_seq",
             [](PyFuncAnimation& s) -> py::object {
                 if (py::len(s.save_seq))
                     return py::iter(py::list(s.save_seq));
                 py::object it = s.iter_gen();
                 if (s.save_count.is_none()) return it;
                 // islice(seq, save_count)
                 return py::module_::import("itertools")
                     .attr("islice")(it, s.save_count);
             });
    cls_animation_3.def("_init_draw",
             [](PyFuncAnimation& s) {
                 s.draw_started = true;
                 if (s.init_func.is_none()) {
                     try {
                         py::object fd =
                             s.iter_gen().attr("__next__")();
                         py::cast(&s).attr("_draw_frame")(fd);
                     } catch (const py::error_already_set& e) {
                         if (!e.matches(PyExc_StopIteration))
                             throw;
                         py::module_::import("warnings")
                             .attr("warn")(py::str(
                                 "Can not start iterating the "
                                 "frames for the initial draw. "
                                 "This can be caused by passing "
                                 "in a 0 length sequence for "
                                 "*frames*."));
                     }
                 } else {
                     py::object drawn = s.init_func();
                     if (s.blit) {
                         if (drawn.is_none())
                             throw std::runtime_error(
                                 "The init_func must return a "
                                 "sequence of Artist objects.");
                         for (auto a : drawn)
                             animSetAnimated(
                                 py::reinterpret_borrow<py::object>(
                                     a),
                                 true);
                     }
                 }
                 s.save_seq = py::list();
             });
    cls_animation_3.def("_draw_frame",
             [](PyFuncAnimation& s, const py::object& framedata) {
                 if (s.cache_frame_data) {
                     s.save_seq.append(framedata);
                     if (!s.save_count.is_none()) {
                         // mpl trims to the last save_count items.
                         size_t cap = s.save_count.cast<size_t>();
                         while (py::len(s.save_seq) > cap)
                             s.save_seq.attr("pop")(0);
                     }
                 }
                 py::object drawn =
                     s.func(framedata, *s.args);
                 if (s.blit && !drawn.is_none())
                     for (auto a : drawn)
                         animSetAnimated(
                             py::reinterpret_borrow<py::object>(a),
                             true);
             });
}

inline void animation_006(py::class_<PyMovieWriter, std::shared_ptr<PyMovieWriter>>& amw) {
    amw.def_readwrite("fps", &PyMovieWriter::fps);
    amw.def_readwrite("codec", &PyMovieWriter::codec);
    amw.def_readwrite("bitrate", &PyMovieWriter::bitrate);
    amw.def_readwrite("metadata", &PyMovieWriter::metadata);
    amw.def_readwrite("extra_args", &PyMovieWriter::extra_args);
    amw.def_readwrite("frame_format",
                       &PyMovieWriter::frame_format);
    amw.def_readwrite("outfile", &PyMovieWriter::outfile);
    amw.def_readwrite("dpi", &PyMovieWriter::dpi);
    amw.def_readwrite("fig", &PyMovieWriter::fig);
    amw.def("setup", &movieWriterSetup, py::arg("fig"),
             py::arg("outfile"), py::arg("dpi") = py::none());
    amw.def("grab_frame",
             [](PyMovieWriter& s, const py::kwargs& kw) {
                 movieWriterGrabFrame(s, py::dict(kw));
             });
    amw.def("finish", &movieWriterFinish);
    amw.def("_supports_transparency",
             [](const PyMovieWriter&) { return false; });
    amw.def_property_readonly("frame_size",
                               [](const PyMovieWriter& s) {
                                   if (!s.fig)
                                       return py::make_tuple(0, 0);
                                   auto e = s.fig->extent();
                                   double dpi0 = s.dpi > 0
                                                     ? s.dpi
                                                     : s.fig->fig()
                                                           .dpi();
                                   double win =
                                       e.width / s.fig->fig().dpi();
                                   double hin =
                                       e.height / s.fig->fig().dpi();
                                   return py::make_tuple(
                                       int(win * dpi0),
                                       int(hin * dpi0));
                               });
    amw.def("saving",
             [](std::shared_ptr<PyMovieWriter> s,
                const py::object& fig, const std::string& outfile,
                const py::object& dpi) {
                 PySavingCtx c{std::move(s), fig, outfile, dpi};
                 return py::cast(c);
             },
             py::arg("fig"), py::arg("outfile"),
             py::arg("dpi") = py::none());
}

inline void animation_007(py::class_<PySavingCtx>& cls_animation_4) {
    cls_animation_4.def("__enter__",
             [](PySavingCtx& c) {
                 movieWriterSetup(*c.w, c.fig, c.outfile, c.dpi);
                 return py::cast(c.w);
             });
    cls_animation_4.def("__exit__",
             [](PySavingCtx& c, const py::args&) {
                 movieWriterFinish(*c.w);
                 return false;
             });
}

inline void animation_008(py::class_<PyMovieWriterPipe, PyMovieWriter,
                   std::shared_ptr<PyMovieWriterPipe>>& cls_animation_5) {
    cls_animation_5.def(py::init([](const py::args&,
                         const py::kwargs&)
            -> std::shared_ptr<PyMovieWriterPipe> {
            throw py::type_error(
                "MovieWriter cannot be instantiated directly. "
                "Please use one of its subclasses.");
        }));
}

inline void animation_009(py::class_<PyFileMovieWriter, PyMovieWriterPipe,
                   std::shared_ptr<PyFileMovieWriter>>& cls_animation_6) {
    cls_animation_6.def(py::init([](const py::args&,
                         const py::kwargs&)
            -> std::shared_ptr<PyFileMovieWriter> {
            throw py::type_error(
                "FileMovieWriter cannot be instantiated "
                "directly. Please use one of its subclasses.");
        }));
}

inline void animation_010(py::class_<PyPillowWriter, PyMovieWriter,
                   std::shared_ptr<PyPillowWriter>>& cls_animation_7, auto&& mkWriter) {
    cls_animation_7.def(py::init([mkWriter](const py::object& fps,
                                 const py::object& codec,
                                 const py::object& bitrate,
                                 const py::object& extra_args,
                                 const py::object& metadata) {
                 return mkWriter(fps, codec, bitrate, extra_args,
                                 metadata, "gif", false, "rgba",
                                 [] {
                                     return std::make_shared<
                                         PyPillowWriter>();
                                 });
             }),
             py::arg("fps") = 5, py::arg("codec") = py::none(),
             py::arg("bitrate") = py::none(),
             py::arg("extra_args") = py::none(),
             py::arg("metadata") = py::none());
    cls_animation_7.def_static("isAvailable", [] { return true; });
}

inline void animation_011(py::class_<PyFFMpegWriter, PyMovieWriterPipe,
                   std::shared_ptr<PyFFMpegWriter>>& cls_animation_8, auto&& mkWriter) {
    cls_animation_8.def(py::init([mkWriter](const py::object& fps,
                                 const py::object& codec,
                                 const py::object& bitrate,
                                 const py::object& extra_args,
                                 const py::object& metadata) {
                 return mkWriter(fps, codec, bitrate, extra_args,
                                 metadata, "ffmpeg", false, "rgba",
                                 [] {
                                     return std::make_shared<
                                         PyFFMpegWriter>();
                                 });
             }),
             py::arg("fps") = 5, py::arg("codec") = py::none(),
             py::arg("bitrate") = py::none(),
             py::arg("extra_args") = py::none(),
             py::arg("metadata") = py::none());
    cls_animation_8.def_static("isAvailable",
                    [] { return encode::FFMpegWriter::available(); });
    cls_animation_8.def_static("bin_path", [] { return std::string("ffmpeg"); });
}

inline void animation_012(py::class_<PyFFMpegFileWriter, PyFileMovieWriter,
                   std::shared_ptr<PyFFMpegFileWriter>>& cls_animation_9, auto&& mkWriter) {
    cls_animation_9.def(py::init([mkWriter](const py::object& fps,
                                 const py::object& codec,
                                 const py::object& bitrate,
                                 const py::object& extra_args,
                                 const py::object& metadata) {
                 return mkWriter(fps, codec, bitrate, extra_args,
                                 metadata, "ffmpeg", false, "png",
                                 [] {
                                     return std::make_shared<
                                         PyFFMpegFileWriter>();
                                 });
             }),
             py::arg("fps") = 5, py::arg("codec") = py::none(),
             py::arg("bitrate") = py::none(),
             py::arg("extra_args") = py::none(),
             py::arg("metadata") = py::none());
    cls_animation_9.def_static("isAvailable",
                    [] { return encode::FFMpegWriter::available(); });
    cls_animation_9.def_static("bin_path", [] { return std::string("ffmpeg"); });
}

inline void animation_013(py::class_<PyImageMagickWriter, PyMovieWriterPipe,
                   std::shared_ptr<PyImageMagickWriter>>& cls_animation_10, auto&& mkWriter) {
    cls_animation_10.def(py::init([mkWriter](const py::object& fps,
                                 const py::object& codec,
                                 const py::object& bitrate,
                                 const py::object& extra_args,
                                 const py::object& metadata) {
                 return mkWriter(fps, codec, bitrate, extra_args,
                                 metadata, "imagemagick", false,
                                 "rgba",
                                 [] {
                                     return std::make_shared<
                                         PyImageMagickWriter>();
                                 });
             }),
             py::arg("fps") = 5, py::arg("codec") = py::none(),
             py::arg("bitrate") = py::none(),
             py::arg("extra_args") = py::none(),
             py::arg("metadata") = py::none());
    cls_animation_10.def_static(
            "isAvailable",
            [] { return encode::ImageMagickWriter::available(); });
    cls_animation_10.def_static("bin_path",
                    [] { return std::string("magick"); });
}

inline void animation_014(py::class_<PyImageMagickFileWriter, PyFileMovieWriter,
                   std::shared_ptr<PyImageMagickFileWriter>>& cls_animation_11, auto&& mkWriter) {
    cls_animation_11.def(py::init([mkWriter](const py::object& fps,
                                 const py::object& codec,
                                 const py::object& bitrate,
                                 const py::object& extra_args,
                                 const py::object& metadata) {
                 return mkWriter(fps, codec, bitrate, extra_args,
                                 metadata, "imagemagick", false,
                                 "png",
                                 [] {
                                     return std::make_shared<
                                         PyImageMagickFileWriter>();
                                 });
             }),
             py::arg("fps") = 5, py::arg("codec") = py::none(),
             py::arg("bitrate") = py::none(),
             py::arg("extra_args") = py::none(),
             py::arg("metadata") = py::none());
    cls_animation_11.def_static(
            "isAvailable",
            [] { return encode::ImageMagickWriter::available(); });
    cls_animation_11.def_static("bin_path",
                    [] { return std::string("magick"); });
}

inline void animation_015(py::class_<PyHTMLWriter, PyFileMovieWriter,
                   std::shared_ptr<PyHTMLWriter>>& cls_animation_12, auto&& mkWriter) {
    cls_animation_12.def(py::init([mkWriter](const py::object& fps,
                                 const py::object& codec,
                                 const py::object& bitrate,
                                 const py::object& extra_args,
                                 const py::object& metadata) {
                 return mkWriter(fps, codec, bitrate, extra_args,
                                 metadata, "", true, "png",
                                 [] {
                                     return std::make_shared<
                                         PyHTMLWriter>();
                                 });
             }),
             py::arg("fps") = 5, py::arg("codec") = py::none(),
             py::arg("bitrate") = py::none(),
             py::arg("extra_args") = py::none(),
             py::arg("metadata") = py::none());
    cls_animation_12.def_static("isAvailable", [] { return true; });
    cls_animation_12.def_readwrite("embed_limit",
                       &PyHTMLWriter::embed_limit);
}

} // namespace vpbind
