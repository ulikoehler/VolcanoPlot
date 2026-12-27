/// @file MlabSpectral.cpp — matplotlib.mlab numerical helpers.
///
/// Formulas mirror matplotlib/mlab.py (_spectral_helper, detrend,
/// window_*, stride_windows, prctile, bivariate_normal, PCA) and
/// scipy's gaussian_kde for the KDE class.

#include "volcano/plot/Mlab.hpp"
#include "MlabInternal.hpp"

#include <algorithm>
#include <format>
#include <numeric>
#include <random>
#include <stdexcept>

namespace volcano::plot::mlab {

SpectralResult spectralHelper(std::span<const float> x,
                              std::span<const float> y,
                              const SpectralConfig& cfg) {
    const bool sameData = y.empty();
    const uint32_t nfft = cfg.nfft > 0 ? cfg.nfft : 256;
    if (cfg.noverlap >= nfft)
        throw std::invalid_argument("noverlap must be less than NFFT");
    const uint32_t padTo = cfg.padTo > 0 ? cfg.padTo : nfft;
    const std::string mode = cfg.mode.empty() ? "psd" : cfg.mode;
    if (!sameData && mode != "psd")
        throw std::invalid_argument(
            "x and y must be equal if mode is not 'psd'");

    // mpl zero-pads short signals to NFFT.
    std::vector<float> xs(x.begin(), x.end());
    if (xs.size() < nfft) xs.resize(nfft, 0.0f);
    std::vector<float> ys(y.begin(), y.end());
    if (!sameData && ys.size() < nfft) ys.resize(nfft, 0.0f);

    bool scaleByFreq = mode == "psd" ? cfg.scaleByFreq : false;
    const uint32_t numFreqs =
        padTo % 2 ? (padTo + 1) / 2 : padTo / 2 + 1;
    const float scalingFactor = 2.0f;

    bool wok = true;
    auto win = cfg.winVals.empty()
        ? windowVals(cfg.window, nfft, &wok) : cfg.winVals;
    if (!wok)
        throw std::invalid_argument(std::format(
            "unrecognized window '{}'", cfg.window));
    if (win.size() < nfft) win.resize(nfft, 0.0f);
    float winSum = 0.0f, winPow = 0.0f;
    for (float w : win) { winSum += w; winPow += w * w; }
    if (std::abs(winSum) < 1e-30f) winSum = 1.0f;
    if (winPow < 1e-30f) winPow = 1.0f;

    // Segments via sliding windows (mpl sliding_window_view stride).
    const uint32_t step = nfft - cfg.noverlap;
    const uint32_t numSegs =
        xs.size() >= nfft
            ? uint32_t((xs.size() - nfft) / step + 1) : 1;

    SpectralResult R;
    R.numFreqs = numFreqs;
    R.numSegs = numSegs;
    R.values.assign(size_t(numFreqs) * numSegs, {0.f, 0.f});

    auto segSpectrum = [&](const std::vector<float>& sig,
                           uint32_t seg,
                           std::vector<std::complex<float>>& out) {
        auto view = std::span<const float>(
            sig.data() + seg * step, nfft);
        auto segData = cfg.detrendFn
            ? cfg.detrendFn(view) : detrend(view, cfg.detrend);
        std::vector<std::complex<float>> d(padTo, {0.f, 0.f});
        uint32_t take = std::min(nfft, padTo);
        for (uint32_t i = 0; i < take; ++i)
            d[i] = std::complex<float>(segData[i] * win[i], 0.0f);
        out = fftN(d);
        out.resize(numFreqs);
    };

    std::vector<std::complex<float>> fx, fy;
    for (uint32_t s = 0; s < numSegs; ++s) {
        segSpectrum(xs, s, fx);
        if (!sameData) segSpectrum(ys, s, fy);
        for (uint32_t k = 0; k < numFreqs; ++k) {
            auto& v = R.values[size_t(k) * numSegs + s];
            if (!sameData) v = std::conj(fx[k]) * fy[k];
            else if (mode == "psd") v = std::conj(fx[k]) * fx[k];
            else if (mode == "magnitude") v = std::abs(fx[k]) / winSum;
            else if (mode == "angle" || mode == "phase")
                v = std::arg(fx[k]);
            else if (mode == "complex") v = fx[k] / winSum;
        }
    }

    if (mode == "psd") {
        // mpl: scale all but DC (and NFFT/2 for even NFFT).
        uint32_t hi = nfft % 2 == 0 ? numFreqs - 1 : numFreqs;
        for (uint32_t k = 1; k < hi; ++k)
            for (uint32_t s = 0; s < numSegs; ++s)
                R.values[size_t(k) * numSegs + s] *= scalingFactor;
        float denom = scaleByFreq ? cfg.Fs * winPow
                                  : winSum * winSum;
        for (auto& v : R.values) v /= denom;
    }

    // mpl t = arange(NFFT/2, len-NFFT/2+1, NFFT-noverlap)/Fs.
    R.freqs.resize(numFreqs);
    for (uint32_t k = 0; k < numFreqs; ++k)
        R.freqs[k] = float(k) * cfg.Fs / float(padTo);
    R.t.resize(numSegs);
    for (uint32_t s = 0; s < numSegs; ++s)
        R.t[s] = (0.5f * float(nfft) + float(s) * float(step)) / cfg.Fs;

    // mpl phase unwrap across frequency (per segment column... mpl
    // unwraps axis=0 — down each frequency column).
    if (mode == "phase") {
        for (uint32_t s = 0; s < numSegs; ++s) {
            float prev = R.values[s].real(), off = 0.0f;
            for (uint32_t k = 1; k < numFreqs; ++k) {
                float cur = R.values[size_t(k) * numSegs + s].real();
                float d = cur - prev;
                if (d > kPi) off -= 2.0f * kPi;
                else if (d < -kPi) off += 2.0f * kPi;
                R.values[size_t(k) * numSegs + s] = cur + off;
                prev = cur;
            }
        }
    }
    return R;
}

std::pair<std::vector<float>, std::vector<float>> psd(
    std::span<const float> x, const SpectralConfig& cfg) {
    SpectralConfig c = cfg;
    c.mode = "psd";
    auto r = spectralHelper(x, {}, c);
    std::vector<float> out(r.numFreqs);
    for (uint32_t k = 0; k < r.numFreqs; ++k) {
        double acc = 0.0;
        for (uint32_t s = 0; s < r.numSegs; ++s)
            acc += r.values[size_t(k) * r.numSegs + s].real();
        out[k] = float(acc / double(r.numSegs));
    }
    return {std::move(out), std::move(r.freqs)};
}

std::pair<std::vector<std::complex<float>>, std::vector<float>> csd(
    std::span<const float> x, std::span<const float> y,
    const SpectralConfig& cfg) {
    SpectralConfig c = cfg;
    c.mode = "psd";
    auto r = spectralHelper(x, y, c);
    std::vector<std::complex<float>> out(r.numFreqs);
    for (uint32_t k = 0; k < r.numFreqs; ++k) {
        std::complex<double> acc{0.0, 0.0};
        for (uint32_t s = 0; s < r.numSegs; ++s)
            acc += std::complex<double>(
                r.values[size_t(k) * r.numSegs + s]);
        out[k] = std::complex<float>(acc / double(r.numSegs));
    }
    return {std::move(out), std::move(r.freqs)};
}

std::pair<std::vector<float>, std::vector<float>> cohere(
    std::span<const float> x, std::span<const float> y,
    const SpectralConfig& cfg) {
    if (x.size() < 2 * size_t(cfg.nfft ? cfg.nfft : 256))
        throw std::invalid_argument(
            "Coherence is calculated by averaging over *NFFT* length "
            "segments. Your signal is too short for your choice of "
            "*NFFT*.");
    auto [pxx, f1] = psd(x, cfg);
    auto [pyy, f2] = psd(y, cfg);
    auto [pxy, f3] = csd(x, y, cfg);
    std::vector<float> out(pxx.size());
    for (size_t k = 0; k < pxx.size(); ++k) {
        float d = pxx[k] * pyy[k];
        float n = std::norm(pxy[k]);
        out[k] = d > 0 ? n / d : 0.0f;
    }
    return {std::move(out), std::move(f1)};
}

SpectralResult specgram(std::span<const float> x,
                        const SpectralConfig& cfg) {
    SpectralConfig c = cfg;
    if (c.mode.empty() || c.mode == "default") c.mode = "psd";
    auto r = spectralHelper(x, {}, c);
    // mpl specgram returns magnitude for psd mode (already real) and
    // |result| otherwise — take abs for all modes.
    for (auto& v : r.values) v = std::abs(v);
    return r;
}

std::pair<std::vector<float>, std::vector<float>> magnitudeSpectrum(
    std::span<const float> x, float Fs, uint32_t padTo,
    std::string_view window) {
    SpectralConfig c;
    c.nfft = uint32_t(x.size());
    c.Fs = Fs; c.padTo = padTo; c.mode = "magnitude";
    c.scaleByFreq = false;
    c.window = std::string(window);
    auto r = spectralHelper(x, {}, c);
    std::vector<float> out(r.numFreqs);
    for (uint32_t k = 0; k < r.numFreqs; ++k)
        out[k] = r.values[size_t(k) * r.numSegs].real();
    return {std::move(out), std::move(r.freqs)};
}

std::pair<std::vector<float>, std::vector<float>> angleSpectrum(
    std::span<const float> x, float Fs, uint32_t padTo,
    std::string_view window) {
    SpectralConfig c;
    c.nfft = uint32_t(x.size());
    c.Fs = Fs; c.padTo = padTo; c.mode = "angle";
    c.scaleByFreq = false;
    c.window = std::string(window);
    auto r = spectralHelper(x, {}, c);
    std::vector<float> out(r.numFreqs);
    for (uint32_t k = 0; k < r.numFreqs; ++k)
        out[k] = r.values[size_t(k) * r.numSegs].real();
    return {std::move(out), std::move(r.freqs)};
}

std::pair<std::vector<float>, std::vector<float>> phaseSpectrum(
    std::span<const float> x, float Fs, uint32_t padTo,
    std::string_view window) {
    SpectralConfig c;
    c.nfft = uint32_t(x.size());
    c.Fs = Fs; c.padTo = padTo; c.mode = "phase";
    c.scaleByFreq = false;
    c.window = std::string(window);
    auto r = spectralHelper(x, {}, c);
    std::vector<float> out(r.numFreqs);
    for (uint32_t k = 0; k < r.numFreqs; ++k)
        out[k] = r.values[size_t(k) * r.numSegs].real();
    return {std::move(out), std::move(r.freqs)};
}

std::pair<std::vector<std::complex<float>>, std::vector<float>>
complexSpectrum(std::span<const float> x, float Fs, uint32_t padTo,
                std::string_view window) {
    SpectralConfig c;
    c.nfft = uint32_t(x.size());
    c.Fs = Fs; c.padTo = padTo; c.mode = "complex";
    c.scaleByFreq = false;
    c.window = std::string(window);
    auto r = spectralHelper(x, {}, c);
    std::vector<std::complex<float>> out(r.numFreqs);
    for (uint32_t k = 0; k < r.numFreqs; ++k)
        out[k] = r.values[size_t(k) * r.numSegs];
    return {std::move(out), std::move(r.freqs)};
}
} // namespace volcano::plot::mlab
