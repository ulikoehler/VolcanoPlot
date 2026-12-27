// animation bindings — generated part 01
#pragma once
#include "../common.hpp"
namespace vpbind {
inline void animation_001(auto&& am) {
    am.def("adjusted_figsize",
           [](double w, double h, double dpi, int n) {
               auto snap = [dpi, n](double inches) {
                   int px = int(std::round(inches * dpi));
                   int rem = px % n;
                   if (rem) px += n - rem;
                   return px / dpi;
               };
               return py::make_tuple(snap(w), snap(h));
           },
           py::arg("w"), py::arg("h"), py::arg("dpi"), py::arg("n"));
}

inline void animation_002(auto&& am, py::class_<PyAnimation, std::shared_ptr<PyAnimation>>& animCls) {
    animCls.def(py::init([](const py::object& fig,
                         const py::object& event_source, bool blit) {
                 auto a = std::make_shared<PyAnimation>();
                 a->fig = fig.cast<std::shared_ptr<PyFigure>>();
                 a->blit = blit;
                 a->event_source = event_source;
                 a->frame_seq =
                     py::cast(a).attr("new_frame_seq")();
                 return a;
             }),
             py::arg("fig"), py::arg("event_source") = py::none(),
             py::arg("blit") = false);
    animCls.def_readwrite("frame_seq", &PyAnimation::frame_seq);
    animCls.def_readwrite("event_source", &PyAnimation::event_source);
    animCls.def_readwrite("blit", &PyAnimation::blit);
    animCls.def_readwrite("_draw_was_started",
                       &PyAnimation::draw_started);
    animCls.def_readwrite("_fig", &PyAnimation::fig);
    animCls.def_property("_blit",
                      [](const PyAnimation& s) { return s.blit; },
                      [](PyAnimation& s, bool b) { s.blit = b; });
        // mpl Animation.new_frame_seq → iter(self._framedata)
        // (AttributeError when no framedata, matching mpl).
    animCls.def("new_frame_seq",
             [](PyAnimation& s) {
                 py::object self = py::cast(&s);
                 return py::iter(self.attr("_framedata"));
             });
    animCls.def("new_saved_frame_seq",
             [](PyAnimation& s) {
                 return py::cast(&s).attr("new_frame_seq")();
             });
    animCls.def("_init_draw",
             [](PyAnimation& s) { s.draw_started = true; });
    animCls.def("_pre_draw",
             [](PyAnimation&, const py::object&, bool) {});
    animCls.def("_post_draw",
             [](PyAnimation& s, const py::object&, bool) {
                 s.fig->fig().markStale();
             });
        // Base _draw_frame is intentionally unbound — accessing it
        // on a bare Animation raises AttributeError like mpl.
    animCls.def("_draw_next_frame",
             [](PyAnimation& s, const py::object& framedata,
                bool blit) {
                 py::object self = py::cast(&s);
                 self.attr("_pre_draw")(framedata, blit);
                 self.attr("_draw_frame")(framedata);
                 self.attr("_post_draw")(framedata, blit);
             },
             py::arg("framedata"), py::arg("blit"));
    animCls.def("_step",
             [](PyAnimation& s) {
                 try {
                     py::object fd = s.frame_seq.attr("__next__")();
                     py::cast(&s).attr("_draw_next_frame")(fd,
                                                         s.blit);
                     return true;
                 } catch (const py::error_already_set& e) {
                     if (e.matches(PyExc_StopIteration))
                         return false;
                     throw;
                 }
             });
    animCls.def("_start", [](PyAnimation& s) {
            py::cast(&s).attr("_init_draw")();
        });
    animCls.def("_stop", [](PyAnimation& s) {
            s.event_source = py::none();
        });
    animCls.def("pause",
             [](PyAnimation& s) { s.paused = true; });
    animCls.def("resume",
             [](PyAnimation& s) { s.paused = false; });
    animCls.def("_draw_was_started_check", [](PyAnimation&) {});
    animCls.def("save",
             [am](PyAnimation& s, const std::string& filename,
                  const py::object& writer, const py::object& fps,
                  const py::object& dpi, const py::object& codec,
                  const py::object& bitrate,
                  const py::object& extra_args,
                  const py::object& metadata,
                  const py::object& extra_anim,
                  const py::object& savefig_kwargs,
                  const py::object& progress_callback) {
                 std::vector<py::object> allAnim{py::cast(&s)};
                 if (!extra_anim.is_none())
                     for (auto e : extra_anim) {
                         py::object eo =
                             py::reinterpret_borrow<py::object>(e);
                         if (eo.attr("_fig").cast<std::shared_ptr<
                                     PyFigure>>() == s.fig)
                             allAnim.push_back(eo);
                     }
                 for (auto& a : allAnim)
                     a.attr("_draw_was_started") = true;
                 // mpl: writer-instance + fps/codec/etc args is a
                 // RuntimeError (checked on the raw args).
                 if (!writer.is_none() &&
                     !py::isinstance<py::str>(writer) &&
                     (!fps.is_none() || !codec.is_none() ||
                      !bitrate.is_none() || !extra_args.is_none() ||
                      !metadata.is_none()))
                     throw std::runtime_error(
                         "Passing in values for arguments fps, "
                         "codec, bitrate, extra_args, or metadata "
                         "is not supported when writer is an "
                         "existing MovieWriter instance. These "
                         "should instead be passed as arguments "
                         "when creating the MovieWriter "
                         "instance.");
                 py::object wr =
                     writer.is_none()
                         ? py::str("ffmpeg")
                         : writer;
                 py::object fpsR = fps;
                 if (fpsR.is_none() &&
                     py::hasattr(py::cast(&s), "_interval"))
                     fpsR = py::float_(1000.0 / s.interval);
                 py::object dpiR =
                     dpi.is_none()
                         ? py::float_(s.fig->fig().dpi())
                         : dpi;
                 py::object wobj = resolveMovieWriter(
                     wr, fpsR, codec, bitrate, extra_args,
                     metadata, am);
                 py::dict skw =
                     savefig_kwargs.is_none()
                         ? py::dict()
                         : py::dict(savefig_kwargs);
                 if (skw.contains("bbox_inches")) {
                     py::module_::import("warnings").attr("warn")(
                         py::str("Warning: discarding the "
                                 "'bbox_inches' argument in "
                                 "'savefig_kwargs' as it may cause "
                                 "frame size to vary, which is "
                                 "inappropriate for animation."));
                     skw.attr("pop")("bbox_inches");
                 }
                 // mpl writer.saving(fig, outfile, dpi): setup →
                 // grab_frame loop → finish.
                 wobj.attr("setup")(py::cast(s.fig), filename,
                                    dpiR);
                 try {
                     animSaveLoop(allAnim, wobj,
                                  progress_callback, skw);
                 } catch (...) {
                     wobj.attr("finish")();
                     throw;
                 }
                 wobj.attr("finish")();
             },
             py::arg("filename"), py::arg("writer") = py::none(),
             py::arg("fps") = py::none(),
             py::arg("dpi") = py::none(),
             py::arg("codec") = py::none(),
             py::arg("bitrate") = py::none(),
             py::arg("extra_args") = py::none(),
             py::arg("metadata") = py::none(),
             py::arg("extra_anim") = py::none(),
             py::arg("savefig_kwargs") = py::none(),
             py::arg("progress_callback") = py::none());
    animCls.def("to_jshtml",
             [](PyAnimation& s, const py::object& fps,
                const py::object& embed_limit) {
                 double f = fps.is_none()
                                ? 1000.0 / s.interval
                                : fps.cast<double>();
                 (void)embed_limit;  // jshtml always embeds
                 auto self = py::cast(&s);
                 self.attr("_init_draw")();
                 auto frames = collectAnimFrames(self);
                 auto enc = encode::createCpuEncoder(
                     encode::ImageFormat::Png);
                 std::vector<std::vector<uint8_t>> pngs;
                 for (auto& d : frames) {
                     self.attr("_draw_next_frame")(d, false);
                     auto* r = s.fig->renderer();
                     r->prepare(s.fig->fig());
                     r->renderFrame(s.fig->fig());
                     auto px =
                         s.fig->backend()->readbackRgba8();
                     auto ext = s.fig->extent();
                     auto res = enc->encode(px, ext.width,
                                            ext.height);
                     if (!res.success)
                         throw std::runtime_error(
                             "to_jshtml: PNG encode failed");
                     pngs.push_back(std::move(res.bytes));
                 }
                 auto ext = s.fig->extent();
                 return encode::jsHtmlFromPngFrames(
                     pngs, f, ext.width, ext.height);
             },
             py::arg("fps") = py::none(),
             py::arg("embed_limit") = py::none());
    animCls.def("to_html5_video",
             [](PyAnimation& s, const py::object& embed_limit) {
                 (void)embed_limit;
                 double f = 1000.0 / s.interval;
                 if (encode::FFMpegWriter::available()) {
                     auto tmp =
                         std::filesystem::temp_directory_path() /
                         "volcano_anim_py.mp4";
                     PyMovieWriter w;
                     w.nativeName = "ffmpeg";
                     w.fps = f;
                     movieWriterSetup(w, py::cast(s.fig),
                                      tmp.string(), py::none());
                     auto self = py::cast(&s);
                     self.attr("_init_draw")();
                     for (auto& d : collectAnimFrames(self)) {
                         self.attr("_draw_next_frame")(d, false);
                         movieWriterGrabFrame(w, py::dict());
                     }
                     movieWriterFinish(w);
                     std::ifstream in(tmp, std::ios::binary);
                     std::vector<uint8_t> bytes(
                         (std::istreambuf_iterator<char>(in)),
                         std::istreambuf_iterator<char>());
                     std::filesystem::remove(tmp);
                     return encode::html5VideoFromMovie(bytes);
                 }
                 return py::cast(&s).attr("to_jshtml")(
                            py::cast(f))
                     .cast<std::string>();
             },
             py::arg("embed_limit") = py::none());
}

inline void animation_003(py::class_<PyTimedAnimation, PyAnimation,
                   std::shared_ptr<PyTimedAnimation>>& cls_animation_1) {
    cls_animation_1.def(py::init([](const py::object& fig, int interval,
                         int repeat_delay, bool repeat,
                         const py::object& event_source,
                         bool blit) {
                 auto a = std::make_shared<PyTimedAnimation>();
                 a->fig = fig.cast<std::shared_ptr<PyFigure>>();
                 a->interval = interval;
                 a->repeat_delay = repeat_delay;
                 a->repeat = repeat;
                 a->blit = blit;
                 a->event_source = event_source;
                 a->frame_seq =
                     py::cast(a).attr("new_frame_seq")();
                 return a;
             }),
             py::arg("fig"), py::arg("interval") = 200,
             py::arg("repeat_delay") = 0, py::arg("repeat") = true,
             py::arg("event_source") = py::none(),
             py::arg("blit") = false);
    cls_animation_1.def_property("_interval",
                      [](const PyTimedAnimation& s) {
                          return s.interval;
                      },
                      [](PyTimedAnimation& s, int v) {
                          s.interval = v;
                      });
    cls_animation_1.def_property("_repeat_delay",
                      [](const PyTimedAnimation& s) {
                          return s.repeat_delay;
                      },
                      [](PyTimedAnimation& s, int v) {
                          s.repeat_delay = v;
                      });
    cls_animation_1.def_property("_repeat",
                      [](const PyTimedAnimation& s) {
                          return s.repeat;
                      },
                      [](PyTimedAnimation& s, bool v) {
                          s.repeat = v;
                      });
}

inline void animation_004(py::class_<PyArtistAnimation, PyTimedAnimation,
                   std::shared_ptr<PyArtistAnimation>>& cls_animation_2) {
    cls_animation_2.def(py::init([](const py::object& fig,
                         const py::object& artists, int interval,
                         int repeat_delay, bool repeat,
                         const py::object& event_source,
                         bool blit) {
                 auto a = std::make_shared<PyArtistAnimation>();
                 a->fig = fig.cast<std::shared_ptr<PyFigure>>();
                 a->interval = interval;
                 a->repeat_delay = repeat_delay;
                 a->repeat = repeat;
                 a->blit = blit;
                 a->event_source = event_source;
                 a->framedata = artists;
                 a->frame_seq =
                     py::cast(a).attr("new_frame_seq")();
                 return a;
             }),
             py::arg("fig"), py::arg("artists"),
             py::arg("interval") = 200,
             py::arg("repeat_delay") = 0, py::arg("repeat") = true,
             py::arg("event_source") = py::none(),
             py::arg("blit") = false);
    cls_animation_2.def_readwrite("_framedata", &PyArtistAnimation::framedata);
    cls_animation_2.def_readwrite("_drawn_artists",
                       &PyArtistAnimation::drawn_artists);
    cls_animation_2.def("_init_draw",
             [](PyArtistAnimation& s) {
                 s.draw_started = true;
                 artistAnimInitDraw(s);
             });
    cls_animation_2.def("_pre_draw",
             [](PyArtistAnimation& s, const py::object&, bool b) {
                 artistAnimPreDraw(s, b);
             });
    cls_animation_2.def("_draw_frame",
             [](PyArtistAnimation& s, const py::object& fd) {
                 artistAnimDrawFrame(s, fd);
             });
}

} // namespace vpbind
