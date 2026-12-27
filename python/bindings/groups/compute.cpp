// python/bindings/groups/compute.cpp — volcanoplot.compute submodule
//
// GPU compute kernels for data-parallel column transforms, with CPU
// fallback per the offload policy ($VOLCANO_COMPUTE or set_backend).
// NaN is the missing-value marker throughout.
#include "../common.hpp"

#include <volcano/compute/Context.hpp>
#include <volcano/compute/Ops.hpp>

namespace vpbind {
namespace {

using volcano::compute::Backend;
using volcano::compute::Context;
using volcano::compute::RangeMode;

std::shared_ptr<Context> g_ctx;

Context* ctx() {
    if (!g_ctx) g_ctx = Context::shared();
    return g_ctx.get();
}

/// Run a span op on the shared context; returns false when the op
/// declined (bad sizes / gpu-only failure).
template <typename F>
bool runOp(F&& f) {
    auto* c = ctx();
    if (!c) return false;
    try { return f(*c); } catch (...) { return false; }
}

template <typename T>
py::array_t<T> asArray1D(py::array_t<T>& a, const char* name) {
    if (a.ndim() != 1)
        throw py::value_error(std::string(name) + " must be 1-D");
    return a;
}

struct ReduceOut {
    double count, sum, mn, mx;
};

template <typename T>
ReduceOut doReduce(std::span<const T> in) {
    volcano::compute::ReduceResult r{};
    auto* c = ctx();
    bool ok = c && runOp([&](Context& cc) {
        return volcano::compute::reduce(cc, in, r); });
    if (!ok) r = volcano::compute::cpu::reduce(in);
    return {r.count, r.sum, r.min, r.max};
}

} // namespace

void register_compute(py::module_& m) {
    auto c = m.def_submodule("compute",
        "GPU compute kernels (median-5, range blank/clamp, reductions, "
        "scan, mask+compact, searchsorted/nearest, crc64). CPU fallback "
        "per offload policy; NaN marks missing values.");

    c.def("gpu_available", [] {
        auto* x = ctx();
        return x && x->valid() && x->backend() != Backend::Cpu;
    }, "True when a Vulkan device with compute is usable.");

    c.def("set_backend", [](const std::string& s) {
        Backend b = Backend::Auto;
        if (s == "gpu") b = Backend::Gpu;
        else if (s == "cpu") b = Backend::Cpu;
        else if (s != "auto")
            throw py::value_error("backend must be auto|gpu|cpu");
        if (auto* x = ctx()) { x->setBackend(b); return; }
        // No GPU context: Cpu is satisfiable, others degrade to auto.
        if (b == Backend::Gpu)
            throw std::runtime_error("no Vulkan device available");
    }, py::arg("backend") = "auto");

    c.def("median5", [](py::array_t<float> in) {
        auto a = asArray1D(in, "in");
        const size_t n = a.size();
        py::array_t<float> out(n);
        std::span<const float> is(a.data(), n);
        std::span<float> os(out.mutable_data(), n);
        bool ok = runOp([&](Context& cc) {
            return volcano::compute::median5(cc, is, os); });
        if (!ok) volcano::compute::cpu::median5(is, os);
        return out;
    }, py::arg("in"),
    "5-point median despike (reflect edges, NaN-last). Returns f32 array.");

    c.def("range_op", [](py::array_t<float> in, double lo, double hi,
                         const std::string& mode) {
        auto a = asArray1D(in, "in");
        const size_t n = a.size();
        RangeMode rm = RangeMode::Blank;
        if (mode == "clamp") rm = RangeMode::Clamp;
        else if (mode != "blank")
            throw py::value_error("mode must be blank|clamp");
        py::array_t<float> out(n);
        std::span<const float> is(a.data(), n);
        std::span<float> os(out.mutable_data(), n);
        bool ok = runOp([&](Context& cc) {
            return volcano::compute::rangeOp(cc, is, os,
                                             float(lo), float(hi), rm); });
        if (!ok) volcano::compute::cpu::rangeOp(is, os,
                                                float(lo), float(hi), rm);
        return out;
    }, py::arg("in"), py::arg("lo"), py::arg("hi"),
    py::arg("mode") = "blank",
    "Blank (out-of-range→NaN) or clamp f32 values to [lo,hi].");

    c.def("reduce_f32", [](py::array_t<float> in) {
        auto a = asArray1D(in, "in");
        ReduceOut r = doReduce<float>(
            std::span<const float>(a.data(), a.size()));
        return py::make_tuple(r.count, r.sum, r.mn, r.mx);
    }, py::arg("in"),
    "(count, sum, min, max) over non-NaN f32 values; empty→min=+inf.");

    c.def("reduce_f64", [](py::array_t<double> in) {
        auto a = asArray1D(in, "in");
        ReduceOut r = doReduce<double>(
            std::span<const double>(a.data(), a.size()));
        return py::make_tuple(r.count, r.sum, r.mn, r.mx);
    }, py::arg("in"),
    "(count, sum, min, max) over non-NaN f64 values; empty→min=+inf.");

    c.def("scan_u32", [](py::array_t<uint32_t> in) {
        auto a = asArray1D(in, "in");
        const size_t n = a.size();
        py::array_t<uint32_t> out(n);
        std::span<const uint32_t> is(a.data(), n);
        std::span<uint32_t> os(out.mutable_data(), n);
        bool ok = runOp([&](Context& cc) {
            return volcano::compute::scanU32(cc, is, os); });
        if (!ok) volcano::compute::cpu::scanU32(is, os);
        return out;
    }, py::arg("in"), "Inclusive u32 prefix scan.");

    c.def("scan_f64", [](py::array_t<double> in) {
        auto a = asArray1D(in, "in");
        const size_t n = a.size();
        py::array_t<double> out(n);
        std::span<const double> is(a.data(), n);
        std::span<double> os(out.mutable_data(), n);
        bool ok = runOp([&](Context& cc) {
            return volcano::compute::scanF64(cc, is, os); });
        if (!ok) volcano::compute::cpu::scanF64(is, os);
        return out;
    }, py::arg("in"), "Inclusive f64 prefix scan.");

    c.def("compact", [](py::array_t<uint32_t> mask,
                        std::vector<py::array_t<double>> cols) {
        auto m = asArray1D(mask, "mask");
        const size_t n = m.size();
        if (cols.empty())
            throw py::value_error("at least one column required");
        std::vector<std::span<const double>> inS;
        std::vector<std::span<double>> outS;
        std::vector<py::array_t<double>> outs;
        inS.reserve(cols.size());
        for (auto& col : cols) {
            auto a = asArray1D(col, "cols");
            if (a.size() != n)
                throw py::value_error("all columns must match mask size");
            py::array_t<double> o(n);
            inS.emplace_back(a.data(), n);
            outS.emplace_back(o.mutable_data(), n);
            outs.push_back(std::move(o));
        }
        uint32_t kept = 0;
        std::span<const uint32_t> ms(m.data(), n);
        bool ok = runOp([&](Context& cc) {
            return volcano::compute::compactF64(cc, ms, inS, outS, kept); });
        if (!ok) {
            std::vector<uint32_t> offs(n + 1);
            kept = volcano::compute::cpu::compactOffsets(ms, offs);
            for (size_t j = 0; j < cols.size(); ++j)
                volcano::compute::cpu::compactApply(
                    inS[j], outS[j], ms, offs);
        }
        py::list res;
        for (size_t j = 0; j < outs.size(); ++j) {
            // Return only the kept prefix.
            py::array_t<double> trimmed(kept);
            std::memcpy(trimmed.mutable_data(), outs[j].data(),
                        kept * sizeof(double));
            res.append(std::move(trimmed));
        }
        return py::make_tuple(kept, res);
    }, py::arg("mask"), py::arg("cols"),
    "Compact SoA f64 columns by mask (nonzero=keep). Returns "
    "(kept, [col0, col1, ...]) with each column trimmed to `kept`.");

    c.def("searchsorted_f64", [](py::array_t<double> xs,
                                 py::array_t<double> qs, int side) {
        auto x = asArray1D(xs, "xs");
        auto q = asArray1D(qs, "qs");
        const size_t nx = x.size(), m = q.size();
        py::array_t<int32_t> out(m);
        std::span<const double> xs_(x.data(), nx);
        std::span<const double> qs_(q.data(), m);
        std::span<int32_t> os(out.mutable_data(), m);
        uint32_t s = side == 0 ? 0u : 1u;
        bool ok = runOp([&](Context& cc) {
            return volcano::compute::searchSorted(cc, xs_, qs_, s, os); });
        if (!ok) volcano::compute::cpu::searchSorted(xs_, qs_, s, os);
        return out;
    }, py::arg("xs"), py::arg("qs"), py::arg("side") = 0,
    "Indices into sorted xs for each query. side: 0=left, 1=right.");

    c.def("nearest_f64", [](py::array_t<double> xs,
                            py::array_t<double> qs) {
        auto x = asArray1D(xs, "xs");
        auto q = asArray1D(qs, "qs");
        const size_t nx = x.size(), m = q.size();
        py::array_t<int32_t> out(m);
        std::span<const double> xs_(x.data(), nx);
        std::span<const double> qs_(q.data(), m);
        std::span<int32_t> os(out.mutable_data(), m);
        bool ok = runOp([&](Context& cc) {
            return volcano::compute::nearest(cc, xs_, qs_, os); });
        if (!ok) volcano::compute::cpu::nearest(xs_, qs_, os);
        return out;
    }, py::arg("xs"), py::arg("qs"),
    "Index of nearest xs element per query (-1 when xs empty).");

    c.def("radix_sort", [](py::array_t<double> keys,
                           py::array_t<uint32_t> pay) {
        auto k = asArray1D(keys, "keys");
        auto p = asArray1D(pay, "pay");
        const size_t n = k.size();
        if (p.size() != n)
            throw py::value_error("keys and pay must have equal length");
        py::array_t<double> ok(n);
        py::array_t<uint32_t> op(n);
        std::memcpy(ok.mutable_data(), k.data(), n * sizeof(double));
        std::memcpy(op.mutable_data(), p.data(), n * sizeof(uint32_t));
        auto* cc = ctx();
        bool done = false;
        if (cc && cc->valid() &&
            cc->backend() != Backend::Cpu) {
            try {
                auto kb = cc->makeBuffer(vk::DeviceSize(n) * 8);
                auto pb = cc->makeBuffer(vk::DeviceSize(n) * 4);
                volcano::compute::upload(
                    *cc, kb,
                    std::span<const std::byte>(
                        reinterpret_cast<const std::byte*>(k.data()),
                        n * 8));
                volcano::compute::upload(
                    *cc, pb,
                    std::span<const std::byte>(
                        reinterpret_cast<const std::byte*>(p.data()),
                        n * 4));
                if (volcano::compute::radixSortF64(
                        *cc, kb, pb, uint32_t(n))) {
                    volcano::compute::download(
                        *cc, kb,
                        std::span<std::byte>(
                            reinterpret_cast<std::byte*>(
                                ok.mutable_data()),
                            n * 8));
                    volcano::compute::download(
                        *cc, pb,
                        std::span<std::byte>(
                            reinterpret_cast<std::byte*>(
                                op.mutable_data()),
                            n * 4));
                    done = true;
                }
            } catch (...) { done = false; }
        }
        if (!done) {
            std::vector<double> vk(ok.mutable_data(),
                                   ok.mutable_data() + n);
            std::vector<uint32_t> vp(op.mutable_data(),
                                     op.mutable_data() + n);
            volcano::compute::cpu::sortF64Pairs(vk, vp);
            std::memcpy(ok.mutable_data(), vk.data(),
                        n * sizeof(double));
            std::memcpy(op.mutable_data(), vp.data(),
                        n * sizeof(uint32_t));
        }
        return py::make_tuple(ok, op);
    }, py::arg("keys"), py::arg("pay"),
    "Stable LSD radix sort of (f64 keys, u32 payloads) pairs. "
    "NaN sorts last; -0.0 < +0.0. Returns (sorted_keys, sorted_pay).");

    c.def("dedup_keep_last", [](py::array_t<double> keys,
                                py::array_t<uint32_t> pay) {
        auto k = asArray1D(keys, "keys");
        auto p = asArray1D(pay, "pay");
        const size_t n = k.size();
        if (p.size() != n)
            throw py::value_error("keys and pay must have equal length");
        // CPU path: reuse sortF64Pairs order then dedupKeepLast.
        std::vector<double> vk(k.data(), k.data() + n);
        std::vector<uint32_t> vp(p.data(), p.data() + n);
        volcano::compute::cpu::sortF64Pairs(vk, vp);
        std::vector<uint32_t> mask(n);
        volcano::compute::cpu::dedupKeepLast(
            std::span<const double>(vk.data(), n),
            std::span<const uint32_t>(vp.data(), n),
            std::span<uint32_t>(mask.data(), n));
        py::array_t<uint32_t> out(n);
        std::memcpy(out.mutable_data(), mask.data(),
                    n * sizeof(uint32_t));
        return out;
    }, py::arg("keys"), py::arg("pay"),
    "Keep-last dedup mask (u32, 1=keep) for (keys, payload=row-index) "
    "pairs; sorts internally. Survivors = pay[mask != 0].");

    c.def("lm_fit", [](py::array_t<double> xs,
                       py::array_t<double> ys,
                       py::array_t<double> ws,
                       py::array_t<uint32_t> pt_off,
                       py::array_t<uint32_t> model,
                       py::array_t<double> p0,
                       py::array_t<double> lo,
                       py::array_t<double> hi,
                       uint32_t max_iter) {
        auto X = asArray1D(xs, "xs"), Y = asArray1D(ys, "ys"),
             W = asArray1D(ws, "ws");
        auto PO = asArray1D(pt_off, "pt_off"),
             M = asArray1D(model, "model");
        auto P0 = asArray1D(p0, "p0"), LO = asArray1D(lo, "lo"),
             HI = asArray1D(hi, "hi");
        const size_t nc = M.size();
        if (X.size() != Y.size() || X.size() != W.size())
            throw py::value_error("xs, ys, ws must have equal length");
        if (PO.size() != nc + 1)
            throw py::value_error("pt_off must have nc+1 entries");
        if (P0.size() != nc * 5 || LO.size() != nc * 5 ||
            HI.size() != nc * 5)
            throw py::value_error("p0/lo/hi must have nc*5 entries");
        py::array_t<double> op(nc * 5), oc(nc);
        volcano::compute::LmFitInput in{
            {X.data(), X.size()}, {Y.data(), Y.size()},
            {W.data(), W.size()}, {PO.data(), PO.size()},
            {M.data(), M.size()}, {P0.data(), P0.size()},
            {LO.data(), LO.size()}, {HI.data(), HI.size()}, max_iter};
        auto* cc = ctx();
        bool ok = cc && cc->valid() && cc->backend() != Backend::Cpu &&
                  volcano::compute::lmFit(
                      *cc, in,
                      std::span<double>(op.mutable_data(), nc * 5),
                      std::span<double>(oc.mutable_data(), nc));
        if (!ok) {
            volcano::compute::cpu::lmFit(
                in, std::span<double>(op.mutable_data(), nc * 5),
                std::span<double>(oc.mutable_data(), nc));
        }
        return py::make_tuple(op, oc);
    }, py::arg("xs"), py::arg("ys"), py::arg("ws"),
    py::arg("pt_off"), py::arg("model"), py::arg("p0"), py::arg("lo"),
    py::arg("hi"), py::arg("max_iter") = 40,
    "Batched GPU Levenberg-Marquardt. xs/ys/ws are flattened points; "
    "pt_off is nc+1 prefix offsets; model selects the predict function "
    "(0-2 endpoint-anchored stretched-exp family, 3 exp_offset, "
    "4 biexp_offset, 5 stretched_offset, 6 gaussian_bump, 7 linear); "
    "p0/lo/hi are nc*5. Returns (params nc*5, cost nc).");

    // Backwards-compatible alias for the original depol-only name.
    c.attr("depol_fit") = c.attr("lm_fit");

    c.def("bucket_stats", [](py::array_t<double> xs,
                             py::array_t<double> vals,
                             py::array_t<double> edges) {
        auto X = asArray1D(xs, "xs"), V = asArray1D(vals, "vals"),
             E = asArray1D(edges, "edges");
        if (X.size() != V.size())
            throw py::value_error("xs and vals must have equal length");
        if (E.size() < 2)
            throw py::value_error("edges must have >= 2 entries");
        const size_t m = E.size() - 1;
        py::array_t<double> count(m), sum(m), mn(m), mx(m);
        std::vector<volcano::compute::BucketStats> st(m);
        auto xsS = std::span<const double>(X.data(), X.size());
        auto vS = std::span<const double>(V.data(), V.size());
        auto eS = std::span<const double>(E.data(), E.size());
        auto stS = std::span<volcano::compute::BucketStats>(
            st.data(), st.size());
        auto* cc = ctx();
        // The span op applies the offload policy itself (GPU with CPU
        // fallback); false here means invalid args or Gpu-policy failure.
        bool ok = cc && volcano::compute::bucketStats(
            *cc, xsS, vS, eS, stS);
        if (!ok) {
            if (cc && cc->backend() == Backend::Gpu)
                throw std::runtime_error(
                    "bucket_stats GPU path failed");
            volcano::compute::cpu::bucketStats(xsS, vS, eS, stS);
        }
        for (size_t b = 0; b < m; ++b) {
            count.mutable_data()[b] = st[b].count;
            sum.mutable_data()[b]   = st[b].sum;
            mn.mutable_data()[b]    = st[b].min;
            mx.mutable_data()[b]    = st[b].max;
        }
        return py::make_tuple(count, sum, mn, mx);
    }, py::arg("xs"), py::arg("vals"), py::arg("edges"),
    "Per-bucket (count, sum, min, max) over (x,v) pairs. edges has m+1 "
    "ascending values; bucket i covers [edges[i], edges[i+1]). NaN "
    "x/v and out-of-range x are skipped; empty buckets give "
    "count=0, min=+inf, max=-inf.");

    c.def("crc64", [](py::bytes b) {
        char* buf = nullptr;
        Py_ssize_t len = 0;
        PyBytes_AsStringAndSize(b.ptr(), &buf, &len);
        return volcano::compute::crc64(
            std::span<const std::byte>(
                reinterpret_cast<const std::byte*>(buf),
                size_t(len)));
    }, py::arg("data"),
    "CRC-64/XZ over bytes (host-side). Returns int.");
}

} // namespace vpbind
