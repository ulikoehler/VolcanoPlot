// tri bindings — generated part 04
#pragma once
#include "../common.hpp"
namespace vpbind {
inline void tri_009(py::class_<pm::GaussianKde, std::shared_ptr<pm::GaussianKde>>& kde) {
    kde.def(py::init([](const py::object& dataset,
                        const py::object& bw_method,
                        const py::object& weights) {
                // scipy convention: dataset is (d, n) — rows are
                // dims, columns are points.
                std::vector<std::vector<float>> dims;
                for (auto r : dataset) {
                    std::vector<float> row;
                    for (auto v : r)
                        row.push_back(py::cast<float>(
                            py::reinterpret_borrow<py::object>(
                                v)));
                    dims.push_back(std::move(row));
                }
                if (dims.empty() || dims[0].empty())
                    throw std::invalid_argument(
                        "GaussianKDE: empty dataset");
                uint32_t d = uint32_t(dims.size());
                uint32_t n = uint32_t(dims[0].size());
                std::vector<float> flat;
                flat.reserve(size_t(n) * d);
                for (uint32_t i = 0; i < n; ++i)
                    for (uint32_t j = 0; j < d; ++j) {
                        if (dims[j].size() != n)
                            throw std::invalid_argument(
                                "GaussianKDE: ragged dataset");
                        flat.push_back(dims[j][i]);
                    }
                std::vector<float> w;
                if (!weights.is_none()) w = toFloats(weights);
                auto k = std::make_shared<pm::GaussianKde>(
                    std::move(flat), d, std::move(w));
                if (!bw_method.is_none()) {
                    if (py::isinstance<py::str>(bw_method)) {
                        auto s = bw_method.cast<std::string>();
                        if (s == "scott") k->scottsFactor();
                        else if (s == "silverman")
                            k->silvermanFactor();
                        else
                            throw std::invalid_argument(
                                "bw_method must be 'scott', "
                                "'silverman', a scalar, or "
                                "callable");
                    } else if (py::hasattr(bw_method, "__call__"))
                        k->setBandwidth(
                            bw_method(k).cast<float>());
                    else
                        k->setBandwidth(
                            bw_method.cast<float>());
                }
                return k;
            }),
            py::arg("dataset"), py::arg("bw_method") = py::none(),
            py::arg("weights") = py::none());
    kde.def("evaluate",
            [](const pm::GaussianKde& k, const py::object& points) {
                std::vector<std::vector<float>> dims;
                for (auto r : points) {
                    std::vector<float> row;
                    for (auto v : r)
                        row.push_back(py::cast<float>(
                            py::reinterpret_borrow<py::object>(
                                v)));
                    dims.push_back(std::move(row));
                }
                uint32_t d = k.dims();
                uint32_t n = uint32_t(dims.empty() ? 0
                                      : dims[0].size());
                std::vector<float> flat;
                flat.reserve(size_t(n) * d);
                for (uint32_t i = 0; i < n; ++i)
                    for (uint32_t j = 0; j < d; ++j)
                        flat.push_back(dims[j][i]);
                return k.evaluate(flat, n);
            }, py::arg("points"));
    kde.def("__call__",
            [](const pm::GaussianKde& k, const py::object& points) {
                return py::cast(k).attr("evaluate")(points);
            }, py::arg("points"));
    kde.def("pdf",
            [](const pm::GaussianKde& k, const py::object& x) {
                return py::cast(k).attr("evaluate")(x);
            }, py::arg("x"));
    kde.def("logpdf",
            [](const pm::GaussianKde& k, const py::object& points) {
                auto v = py::cast(k).attr("evaluate")(points)
                    .cast<std::vector<float>>();
                std::vector<float> out;
                for (float p : v)
                    out.push_back(std::log(std::max(p, 1e-30f)));
                return out;
            }, py::arg("points"));
    kde.def("resample",
            [](const pm::GaussianKde& k, int size,
               const py::object& seed) {
                auto v = k.resample(
                    uint32_t(size),
                    seed.is_none()
                        ? 0x9e3779b97f4a7c15ULL
                        : seed.cast<uint64_t>());
                py::list out;
                for (uint32_t i = 0; i < uint32_t(size); ++i)
                    out.append(py::cast(std::vector<float>(
                        v.begin() + i * k.dims(),
                        v.begin() + (i + 1) * k.dims())));
                return out;
            },
            py::arg("size") = 1, py::arg("seed") = py::none());
    kde.def("scotts_factor", &pm::GaussianKde::scottsFactor);
    kde.def("silverman_factor", &pm::GaussianKde::silvermanFactor);
    kde.def("set_bandwidth",
            [](pm::GaussianKde& k, const py::object& bw) {
                if (py::isinstance<py::str>(bw)) {
                    auto s = bw.cast<std::string>();
                    if (s == "scott") k.scottsFactor();
                    else if (s == "silverman") k.silvermanFactor();
                    else throw std::invalid_argument(
                        "unknown bw_method");
                } else if (py::hasattr(bw, "__call__"))
                    k.setBandwidth(bw(py::cast(k)).cast<float>());
                else
                    k.setBandwidth(bw.cast<float>());
            }, py::arg("bw_method"));
    kde.def("covariance_factor",
            [](const pm::GaussianKde& k) { return k.factor(); });
    kde.def_property_readonly("factor",
            [](const pm::GaussianKde& k) { return k.factor(); });
    kde.def_property_readonly("covariance",
            [](const pm::GaussianKde& k) {
                py::list out;
                uint32_t d = k.dims();
                for (uint32_t j = 0; j < d; ++j)
                    out.append(py::cast(std::vector<float>(
                        k.covariance().begin() + j * d,
                        k.covariance().begin() + (j + 1) * d)));
                return out;
            });
    kde.def_property_readonly("d", &pm::GaussianKde::dims);
    kde.def_property_readonly("n", &pm::GaussianKde::n);
}

inline void tri_010(py::module_& m) {
    auto mm = m.def_submodule("mlab");
    // mpl _spectral_helper kwarg parsing — supports named windows,
    // window sequences, window callables (window(np.ones(NFFT)))
    // and callable detrenders (applied per segment).
    auto cfgFrom = [](int nfft, float fs,
                      const py::object& detrend,
                      const py::object& window, int noverlap,
                      int pad_to, const py::object& scale_by_freq,
                      const py::object& mode) {
        pm::SpectralConfig c;
        if (nfft > 0) c.nfft = uint32_t(nfft);
        if (fs > 0) c.Fs = fs;
        if (!detrend.is_none()) {
            if (py::isinstance<py::str>(detrend))
                c.detrend = pm::detrendKey(
                    detrend.cast<std::string>());
            else if (py::hasattr(detrend, "__call__")) {
                c.detrendFn = [fn = py::cast<py::function>(detrend)](
                    std::span<const float> seg) {
                    return toFloats(fn(py::cast(
                        std::vector<float>(seg.begin(),
                                           seg.end()))));
                };
            }
        }
        if (!window.is_none()) {
            if (py::isinstance<py::str>(window))
                c.window = window.cast<std::string>();
            else if (py::hasattr(window, "__call__")) {
                std::vector<float> ones(c.nfft, 1.0f);
                c.winVals = toFloats(window(py::cast(ones)));
            } else
                c.winVals = toFloats(window);
        }
        if (noverlap > 0) c.noverlap = uint32_t(noverlap);
        if (pad_to > 0) c.padTo = uint32_t(pad_to);
        if (!scale_by_freq.is_none())
            c.scaleByFreq = scale_by_freq.cast<bool>();
        if (!mode.is_none())
            c.mode = mode.cast<std::string>();
        return c;
    };
    tri_006(cfgFrom, mm);
    tri_007(cfgFrom, mm);
    auto cls_tri_6 = py::class_<pm::Pca, std::shared_ptr<pm::Pca>>(mm, "PCA");
    // mpl mlab.PCA — covariance-eigen PCA over numObs × numVars.
    tri_008(cls_tri_6);
    // mpl mlab.GaussianKDE — scipy gaussian_kde surface.
    py::class_<pm::GaussianKde, std::shared_ptr<pm::GaussianKde>>
        kde(mm, "GaussianKDE");
    tri_009(kde);
}

} // namespace vpbind
