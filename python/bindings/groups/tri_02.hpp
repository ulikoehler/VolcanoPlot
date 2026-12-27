// tri bindings — generated part 02
#pragma once
#include "../common.hpp"
namespace vpbind {
inline void tri_006(auto&& cfgFrom, auto&& mm) {
    mm.def("detrend_none",
           [](const py::object& x) {
               return pm::detrendNone(toFloats(x));
           }, py::arg("x"));
    mm.def("detrend_mean",
             [](const py::object& x) {
                 return pm::detrendMean(toFloats(x));
             }, py::arg("x"));
    mm.def("detrend_linear",
             [](const py::object& y) {
                 return pm::detrendLinear(toFloats(y));
             }, py::arg("y"));
    mm.def("detrend",
             [](const py::object& x, const py::object& key,
                const py::object& axis) {
                 (void)axis;
                 // mpl: key None/'default'/'constant'/'mean' →
                 // detrend_mean; 'linear' → detrend_linear;
                 // 'none' → detrend_none; callable → apply.
                 if (key.is_none() || py::isinstance<py::str>(key)) {
                     auto k = key.is_none()
                         ? pm::Detrend::Mean
                         : pm::detrendKey(
                               key.cast<std::string>());
                     return py::object(py::cast(
                         pm::detrend(toFloats(x), k)));
                 }
                 // Callable key → key(x) (mpl applies it per axis).
                 return py::object(key(x));
             },
             py::arg("x"), py::arg("key") = py::none(),
             py::arg("axis") = py::none());
    mm.def("window_none",
             [](const py::object& x) {
                 return pm::windowNone(toFloats(x));
             }, py::arg("x"));
    mm.def("window_hanning",
             [](const py::object& x) {
                 return pm::windowHanning(toFloats(x));
             }, py::arg("x"));
    mm.def("apply_window",
             [](const py::object& x, const py::object& window,
                int axis, bool return_window) {
                 (void)axis;
                 auto xs = toFloats(x);
                 std::vector<float> w;
                 if (py::isinstance<py::str>(window))
                     w = pm::windowByName(
                         window.cast<std::string>(), xs.size());
                 else if (py::hasattr(window, "__call__")) {
                     // mpl: window(np.ones(N)).
                     std::vector<float> ones(xs.size(), 1.0f);
                     auto r = window(py::cast(ones));
                     w = toFloats(r);
                 } else {
                     w = toFloats(window);
                 }
                 auto out = pm::applyWindow(xs, w);
                 if (return_window)
                     return py::object(py::make_tuple(
                         py::cast(out), py::cast(w)));
                 return py::object(py::cast(out));
             },
             py::arg("x"), py::arg("window"),
             py::arg("axis") = 0,
             py::arg("return_window") = false);
    mm.def("stride_windows",
             [](const py::object& x, uint32_t n,
                const py::object& noverlap, int axis) {
                 (void)axis;
                 uint32_t ov = noverlap.is_none()
                     ? 0u : noverlap.cast<uint32_t>();
                 auto segs = pm::strideWindows(toFloats(x), n, ov);
                 py::list out;
                 for (auto& s : segs) out.append(py::cast(s));
                 return out;
             },
             py::arg("x"), py::arg("n"),
             py::arg("noverlap") = py::none(), py::arg("axis") = 0);
    mm.def("psd",
             [cfgFrom](const py::object& x, const py::object& nfft,
                const py::object& fs, const py::object& detrend,
                const py::object& window,
                const py::object& noverlap,
                const py::object& pad_to,
                const py::object& sides,
                const py::object& scale_by_freq) {
                 auto c = cfgFrom(
                     nfft.is_none() ? 0 : nfft.cast<int>(),
                     fs.is_none() ? 0.0f : fs.cast<float>(),
                     detrend, window,
                     noverlap.is_none() ? 0 : noverlap.cast<int>(),
                     pad_to.is_none() ? 0 : pad_to.cast<int>(),
                     scale_by_freq, py::none());
                 auto [v, f] = pm::psd(toFloats(x), c);
                 return py::make_tuple(py::cast(v), py::cast(f));
             },
             py::arg("x"), py::arg("NFFT") = py::none(),
             py::arg("Fs") = py::none(),
             py::arg("detrend") = py::none(),
             py::arg("window") = py::none(),
             py::arg("noverlap") = py::none(),
             py::arg("pad_to") = py::none(),
             py::arg("sides") = py::none(),
             py::arg("scale_by_freq") = py::none());
    mm.def("csd",
             [cfgFrom](const py::object& x, const py::object& y,
                const py::object& nfft, const py::object& fs,
                const py::object& detrend,
                const py::object& window,
                const py::object& noverlap,
                const py::object& pad_to,
                const py::object& sides,
                const py::object& scale_by_freq) {
                 auto c = cfgFrom(
                     nfft.is_none() ? 0 : nfft.cast<int>(),
                     fs.is_none() ? 0.0f : fs.cast<float>(),
                     detrend, window,
                     noverlap.is_none() ? 0 : noverlap.cast<int>(),
                     pad_to.is_none() ? 0 : pad_to.cast<int>(),
                     scale_by_freq, py::none());
                 auto [v, f] =
                     pm::csd(toFloats(x), toFloats(y), c);
                 py::list out;
                 for (auto& z : v)
                     out.append(std::complex<double>(
                         z.real(), z.imag()));
                 return py::make_tuple(py::object(out), py::cast(f));
             },
             py::arg("x"), py::arg("y"),
             py::arg("NFFT") = py::none(),
             py::arg("Fs") = py::none(),
             py::arg("detrend") = py::none(),
             py::arg("window") = py::none(),
             py::arg("noverlap") = py::none(),
             py::arg("pad_to") = py::none(),
             py::arg("sides") = py::none(),
             py::arg("scale_by_freq") = py::none());
    mm.def("cohere",
             [cfgFrom](const py::object& x, const py::object& y,
                const py::object& nfft, const py::object& fs,
                const py::object& detrend,
                const py::object& window, const py::object& noverlap,
                const py::object& pad_to,
                const py::object& sides,
                const py::object& scale_by_freq) {
                 auto c = cfgFrom(
                     nfft.is_none() ? 0 : nfft.cast<int>(),
                     fs.is_none() ? 0.0f : fs.cast<float>(),
                     detrend, window,
                     noverlap.is_none() ? 0
                                        : noverlap.cast<int>(),
                     pad_to.is_none() ? 0 : pad_to.cast<int>(),
                     scale_by_freq, py::none());
                 auto [v, f] =
                     pm::cohere(toFloats(x), toFloats(y), c);
                 return py::make_tuple(py::cast(v), py::cast(f));
             },
             py::arg("x"), py::arg("y"),
             py::arg("NFFT") = py::none(),
             py::arg("Fs") = py::none(),
             py::arg("detrend") = py::none(),
             py::arg("window") = py::none(),
             py::arg("noverlap") = py::none(),
             py::arg("pad_to") = py::none(),
             py::arg("sides") = py::none(),
             py::arg("scale_by_freq") = py::none());
    mm.def("specgram",
             [cfgFrom](const py::object& x, const py::object& nfft,
                const py::object& fs, const py::object& detrend,
                const py::object& window,
                const py::object& noverlap,
                const py::object& pad_to,
                const py::object& sides,
                const py::object& scale_by_freq,
                const py::object& mode) {
                 auto c = cfgFrom(
                     nfft.is_none() ? 0 : nfft.cast<int>(),
                     fs.is_none() ? 0.0f : fs.cast<float>(),
                     detrend, window,
                     noverlap.is_none() ? 0 : noverlap.cast<int>(),
                     pad_to.is_none() ? 0 : pad_to.cast<int>(),
                     scale_by_freq, mode);
                 auto r = pm::specgram(toFloats(x), c);
                 // mpl returns (spectrum, freqs, t) —
                 // spectrum is numFreqs × numSegs.
                 py::list rows;
                 for (uint32_t k = 0; k < r.numFreqs; ++k) {
                     std::vector<float> row(r.numSegs);
                     for (uint32_t s = 0; s < r.numSegs; ++s)
                         row[s] = r.values[
                             size_t(k) * r.numSegs + s].real();
                     rows.append(py::cast(row));
                 }
                 return py::make_tuple(py::object(rows),
                                       py::cast(r.freqs),
                                       py::cast(r.t));
             },
             py::arg("x"), py::arg("NFFT") = py::none(),
             py::arg("Fs") = py::none(),
             py::arg("detrend") = py::none(),
             py::arg("window") = py::none(),
             py::arg("noverlap") = py::none(),
             py::arg("pad_to") = py::none(),
             py::arg("sides") = py::none(),
             py::arg("scale_by_freq") = py::none(),
             py::arg("mode") = py::none());
    mm.def("magnitude_spectrum",
             [](const py::object& x, const py::object& fs,
                const py::object& window, const py::object& pad_to,
                const py::object& sides) {
                 (void)sides;
                 float fsv = fs.is_none() ? 0.0f
                                        : fs.cast<float>();
                 int pad = pad_to.is_none() ? 0
                                            : pad_to.cast<int>();
                 auto w = window.is_none()
                     ? std::string("hann")
                     : window.cast<std::string>();
                 auto [v, f] = pm::magnitudeSpectrum(
                     toFloats(x), fsv > 0 ? fsv : 2.0f,
                     uint32_t(pad), w);
                 return py::make_tuple(py::cast(v), py::cast(f));
             },
             py::arg("x"), py::arg("Fs") = py::none(),
             py::arg("window") = py::none(),
             py::arg("pad_to") = py::none(),
             py::arg("sides") = py::none());
    mm.def("angle_spectrum",
             [](const py::object& x, const py::object& fs,
                const py::object& window, const py::object& pad_to,
                const py::object& sides) {
                 (void)sides;
                 float fsv = fs.is_none() ? 0.0f
                                        : fs.cast<float>();
                 int pad = pad_to.is_none() ? 0
                                            : pad_to.cast<int>();
                 auto w = window.is_none()
                     ? std::string("hann")
                     : window.cast<std::string>();
                 auto [v, f] = pm::angleSpectrum(
                     toFloats(x), fsv > 0 ? fsv : 2.0f,
                     uint32_t(pad), w);
                 return py::make_tuple(py::cast(v), py::cast(f));
             },
             py::arg("x"), py::arg("Fs") = py::none(),
             py::arg("window") = py::none(),
             py::arg("pad_to") = py::none(),
             py::arg("sides") = py::none());
    mm.def("phase_spectrum",
             [](const py::object& x, const py::object& fs,
                const py::object& window, const py::object& pad_to,
                const py::object& sides) {
                 (void)sides;
                 float fsv = fs.is_none() ? 0.0f
                                        : fs.cast<float>();
                 int pad = pad_to.is_none() ? 0
                                            : pad_to.cast<int>();
                 auto w = window.is_none()
                     ? std::string("hann")
                     : window.cast<std::string>();
                 auto [v, f] = pm::phaseSpectrum(
                     toFloats(x), fsv > 0 ? fsv : 2.0f,
                     uint32_t(pad), w);
                 return py::make_tuple(py::cast(v), py::cast(f));
             },
             py::arg("x"), py::arg("Fs") = py::none(),
             py::arg("window") = py::none(),
             py::arg("pad_to") = py::none(),
             py::arg("sides") = py::none());
    mm.def("complex_spectrum",
             [](const py::object& x, const py::object& fs,
                const py::object& window, const py::object& pad_to,
                const py::object& sides) {
                 (void)sides;
                 float fsv = fs.is_none() ? 0.0f
                                        : fs.cast<float>();
                 int pad = pad_to.is_none() ? 0
                                            : pad_to.cast<int>();
                 auto w = window.is_none()
                     ? std::string("hann")
                     : window.cast<std::string>();
                 auto [v, f] = pm::complexSpectrum(
                     toFloats(x), fsv > 0 ? fsv : 2.0f,
                     uint32_t(pad), w);
                 py::list out;
                 for (auto& z : v)
                     out.append(std::complex<double>(
                         z.real(), z.imag()));
                 return py::make_tuple(py::object(out), py::cast(f));
             },
             py::arg("x"), py::arg("Fs") = py::none(),
             py::arg("window") = py::none(),
             py::arg("pad_to") = py::none(),
             py::arg("sides") = py::none());
}

} // namespace vpbind
