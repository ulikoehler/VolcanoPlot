// axes bindings — generated part 12
#pragma once
#include "../common.hpp"
namespace vpbind {
inline void axes_012(py::class_<PyAxes>& cls_axes_1) {
    cls_axes_1.def("csd",
                 [](PyAxes& a, const py::object& x, const py::object& y,
                    float Fs, int nfft, int noverlap,
                    const std::string& window, const py::object& color,
                    const std::string& label) {
                     plot::CsdConfig cfg;
                     cfg.sampleRate = Fs;
                     cfg.nfft = nfft > 0 ? uint32_t(nfft) : 0;
                     cfg.noverlap = noverlap > 0 ? uint32_t(noverlap) : 0;
                     cfg.window =
                         windowByName<plot::CsdConfig::Window>(window);
                     cfg.color = lineColor(
                         color, plot::Color::fromRgba8(31, 119, 180, 255));
                     cfg.label = label;
                     auto* p = static_cast<plot::CsdPlot*>(
                         a.ax->addPlot(std::make_unique<plot::CsdPlot>(
                             toFloats(x), toFloats(y), cfg)));
                     p->ensureComputed();
                     // mpl returns (Pxy, freqs).
                     return py::make_tuple(py::cast(p->values()),
                                           py::cast(p->frequencies()));
                 },
                 py::arg("x"), py::arg("y"), py::arg("Fs") = 2.0f,
                 py::arg("NFFT") = 0, py::arg("noverlap") = 0,
                 py::arg("window") = "hann", py::arg("color") = py::none(),
                 py::arg("label") = "");
    cls_axes_1.def("specgram",
                 [](PyAxes& a, const py::object& x, float Fs, int nfft,
                    int noverlap, const py::object& cmap) {
                     plot::SpecgramConfig cfg;
                     cfg.sampleRate = Fs;
                     if (nfft > 0) cfg.nfft = uint32_t(nfft);
                     // mpl default: noverlap = NFFT // 2.
                     cfg.noverlap = noverlap >= 0
                         ? uint32_t(noverlap)
                         : cfg.nfft / 2;
                     if (!cmap.is_none())
                         cfg.cmap = &cmapByName(cmap.cast<std::string>());
                     auto* p = static_cast<plot::SpecgramPlot*>(
                         a.ax->addPlot(std::make_unique<plot::SpecgramPlot>(
                             toFloats(x), cfg)));
                     p->ensureComputed();
                     // mpl returns (spectrum, freqs, t, im); spectrum is
                     // nfreq × ntime. Native data is row-major [freq][t].
                     const uint32_t nr = p->numRows(), nc = p->numCols();
                     const auto& dat = p->data();
                     py::list rows;
                     for (uint32_t k = 0; k < nr; ++k)
                         rows.append(py::cast(std::vector<float>(
                             dat.begin() + k * nc,
                             dat.begin() + (k + 1) * nc)));
                     // freqs: k * Fs / NFFT (one-sided); t: window centers.
                     const float nf = 2.0f * static_cast<float>(nr);
                     std::vector<float> freqs(nr), t(nc);
                     const uint32_t hop = static_cast<uint32_t>(nf) -
                         cfg.noverlap;
                     for (uint32_t k = 0; k < nr; ++k)
                         freqs[k] = static_cast<float>(k) * Fs / nf;
                     for (uint32_t i = 0; i < nc; ++i)
                         t[i] = (static_cast<float>(i * hop) +
                                 nf * 0.5f) / Fs;
                     return py::make_tuple(py::cast<py::object>(rows),
                                           py::cast(freqs), py::cast(t),
                                           wrapArtist(a.owner, a.ax, p));
                 },
                 py::arg("x"), py::arg("Fs") = 2.0f, py::arg("NFFT") = 256,
                 py::arg("noverlap") = -1, py::arg("cmap") = py::none());
    cls_axes_1.def("cohere",
                 [](PyAxes& a, const py::object& x, const py::object& y,
                    float Fs, int nfft, int noverlap,
                    const std::string& window, const py::object& color,
                    const std::string& label) {
                     plot::CohereConfig cfg;
                     cfg.sampleRate = Fs;
                     cfg.nfft = nfft > 0 ? uint32_t(nfft) : 0;
                     cfg.noverlap = noverlap > 0 ? uint32_t(noverlap) : 0;
                     cfg.window =
                         windowByName<plot::CohereConfig::Window>(window);
                     cfg.color = lineColor(
                         color, plot::Color::fromRgba8(31, 119, 180, 255));
                     cfg.label = label;
                     auto* p = static_cast<plot::CoherePlot*>(
                         a.ax->addPlot(std::make_unique<plot::CoherePlot>(
                             toFloats(x), toFloats(y), cfg)));
                     p->ensureComputed();
                     // mpl returns (Cxy, freqs).
                     return py::make_tuple(py::cast(p->values()),
                                           py::cast(p->frequencies()));
                 },
                 py::arg("x"), py::arg("y"), py::arg("Fs") = 2.0f,
                 py::arg("NFFT") = 0, py::arg("noverlap") = 0,
                 py::arg("window") = "hann", py::arg("color") = py::none(),
                 py::arg("label") = "");
    cls_axes_1.def("xcorr",
                 [](PyAxes& a, const py::object& x, const py::object& y,
                    bool normed, int maxlags, const py::object& color,
                    const std::string& label) {
                     // mpl raises ValueError when maxlags >= len(x) or < 1.
                     const auto nx = toFloats(x).size();
                     if (maxlags < 1 || maxlags >= static_cast<int>(nx))
                         throw std::invalid_argument(std::format(
                             "maxlags must be None or strictly positive "
                             "< {}", nx));
                     plot::XCorrConfig cfg;
                     cfg.normed = normed;
                     cfg.maxLags = uint32_t(maxlags);
                     cfg.color = lineColor(
                         color, plot::Color::fromRgba8(31, 119, 180, 255));
                     cfg.label = label;
                     std::unique_ptr<plot::XCorrPlot> xp;
                     if (y.is_none())
                         xp = std::make_unique<plot::XCorrPlot>(
                             toFloats(x), cfg);
                     else
                         xp = std::make_unique<plot::XCorrPlot>(
                             toFloats(x), toFloats(y), cfg);
                     auto* raw = xp.get();
                     a.ax->addPlot(std::move(xp));
                     raw->ensureComputed();
                     // mpl returns (lags, c, line, b).
                     return py::make_tuple(py::cast(raw->lags()),
                                           py::cast(raw->values()),
                                           wrapArtist(a.owner, a.ax, raw),
                                           py::none());
                 },
                 py::arg("x"), py::arg("y") = py::none(),
                 py::arg("normed") = true, py::arg("maxlags") = 10,
                 py::arg("color") = py::none(), py::arg("label") = "");
    cls_axes_1.def("acorr",
                 [](PyAxes& a, const py::object& x, bool normed, int maxlags,
                    const py::object& color, const std::string& label) {
                     const auto nx = toFloats(x).size();
                     if (maxlags < 1 || maxlags >= static_cast<int>(nx))
                         throw std::invalid_argument(std::format(
                             "maxlags must be None or strictly positive "
                             "< {}", nx));
                     plot::XCorrConfig cfg;
                     cfg.normed = normed;
                     cfg.maxLags = uint32_t(maxlags);
                     cfg.color = lineColor(
                         color, plot::Color::fromRgba8(31, 119, 180, 255));
                     cfg.label = label;
                     auto* p = static_cast<plot::XCorrPlot*>(
                         a.ax->addPlot(std::make_unique<plot::XCorrPlot>(
                             toFloats(x), cfg)));
                     p->ensureComputed();
                     return py::make_tuple(py::cast(p->lags()),
                                           py::cast(p->values()),
                                           wrapArtist(a.owner, a.ax, p),
                                           py::none());
                 },
                 py::arg("x"), py::arg("normed") = true,
                 py::arg("maxlags") = 10, py::arg("color") = py::none(),
                 py::arg("label") = "");
    cls_axes_1.def("magnitude_spectrum",
                 [](PyAxes& a, const py::object& x, float Fs,
                    const std::string& scale, const std::string& window,
                    const py::object& color, const std::string& label) {
                     plot::SpectrumConfig cfg;
                     cfg.type = plot::SpectrumType::Magnitude;
                     cfg.scale = scale == "dB" ? plot::SpectrumScale::dB
                                               : plot::SpectrumScale::Linear;
                     cfg.sampleRate = Fs;
                     cfg.window =
                         windowByName<plot::SpectrumConfig::Window>(window);
                     cfg.color = lineColor(
                         color, plot::Color::fromRgba8(31, 119, 180, 255));
                     cfg.label = label;
                     auto* p = static_cast<plot::SpectrumPlot*>(
                         a.ax->addPlot(std::make_unique<plot::SpectrumPlot>(
                             toFloats(x), cfg)));
                     p->ensureComputed();
                     return py::make_tuple(py::cast(p->values()),
                                           py::cast(p->frequencies()),
                                           wrapArtist(a.owner, a.ax, p));
                 },
                 py::arg("x"), py::arg("Fs") = 2.0f,
                 py::arg("scale") = "linear", py::arg("window") = "hann",
                 py::arg("color") = py::none(), py::arg("label") = "");
    cls_axes_1.def("phase_spectrum",
                 [](PyAxes& a, const py::object& x, float Fs,
                    const std::string& window, const py::object& color,
                    const std::string& label) {
                     plot::SpectrumConfig cfg;
                     cfg.type = plot::SpectrumType::Phase;
                     cfg.sampleRate = Fs;
                     cfg.window =
                         windowByName<plot::SpectrumConfig::Window>(window);
                     cfg.color = lineColor(
                         color, plot::Color::fromRgba8(31, 119, 180, 255));
                     cfg.label = label;
                     auto* p = static_cast<plot::SpectrumPlot*>(
                         a.ax->addPlot(std::make_unique<plot::SpectrumPlot>(
                             toFloats(x), cfg)));
                     p->ensureComputed();
                     return py::make_tuple(py::cast(p->values()),
                                           py::cast(p->frequencies()),
                                           wrapArtist(a.owner, a.ax, p));
                 },
                 py::arg("x"), py::arg("Fs") = 2.0f,
                 py::arg("window") = "hann", py::arg("color") = py::none(),
                 py::arg("label") = "");
    cls_axes_1.def("angle_spectrum",
                 [](PyAxes& a, const py::object& x, float Fs,
                    const std::string& window, const py::object& color,
                    const std::string& label) {
                     plot::SpectrumConfig cfg;
                     cfg.type = plot::SpectrumType::Angle;
                     cfg.sampleRate = Fs;
                     cfg.window =
                         windowByName<plot::SpectrumConfig::Window>(window);
                     cfg.color = lineColor(
                         color, plot::Color::fromRgba8(31, 119, 180, 255));
                     cfg.label = label;
                     auto* p = static_cast<plot::SpectrumPlot*>(
                         a.ax->addPlot(std::make_unique<plot::SpectrumPlot>(
                             toFloats(x), cfg)));
                     p->ensureComputed();
                     return py::make_tuple(py::cast(p->values()),
                                           py::cast(p->frequencies()),
                                           wrapArtist(a.owner, a.ax, p));
                 },
                 py::arg("x"), py::arg("Fs") = 2.0f,
                 py::arg("window") = "hann", py::arg("color") = py::none(),
                 py::arg("label") = "");
            // ── Misc mpl plot types ──
    cls_axes_1.def("ecdf",
                 [](PyAxes& a, const py::object& x, bool complementary,
                    bool markers, bool fill, const py::object& color,
                    const std::string& label) {
                     plot::ECDFConfig cfg;
                     cfg.complementary = complementary;
                     cfg.markers = markers;
                     cfg.fill = fill;
                     cfg.color = lineColor(
                         color, plot::Color::fromRgba8(31, 119, 180, 255));
                     cfg.label = label;
                     auto* p = a.ax->addPlot(
                         std::make_unique<plot::ECDFPlot>(
                             toFloats(x), cfg));
                     return wrapArtist(a.owner, a.ax, p);
                 },
                 py::arg("x"), py::arg("complementary") = false,
                 py::arg("markers") = false, py::arg("fill") = false,
                 py::arg("color") = py::none(), py::arg("label") = "");
    cls_axes_1.def("spy",
                 [](PyAxes& a, const py::object& z, float precision,
                    float markersize, const py::object& color) {
                     auto [data, dims] = flat2d(z);
                     plot::SpyConfig cfg;
                     cfg.precision = precision;
                     cfg.markerSize = markersize * pt2px(*a.ax);
                     cfg.color = lineColor(
                         color, plot::Color::fromRgba8(31, 119, 180, 255));
                     auto* p = a.ax->addPlot(
                         std::make_unique<plot::SpyPlot>(
                             std::move(data), dims.first, dims.second,
                             cfg));
                     return wrapArtist(a.owner, a.ax, p);
                 },
                 py::arg("Z"), py::arg("precision") = 0.0f,
                 py::arg("markersize") = 10.0f,
                 py::arg("color") = py::none());
    cls_axes_1.def("matshow",
                 [](PyAxes& a, const py::object& z, const py::object& cmap) {
                     auto [data, dims] = flat2d(z);
                     plot::MatshowConfig cfg;
                     if (!cmap.is_none()) cfg.cmap = &cmapArg(cmap);
                     auto* p = a.ax->addPlot(
                         std::make_unique<plot::MatshowPlot>(
                             std::move(data), dims.first, dims.second,
                             cfg));
                     return wrapArtist(a.owner, a.ax, p);
                 },
                 py::arg("A"), py::arg("cmap") = py::none());
}

} // namespace vpbind
