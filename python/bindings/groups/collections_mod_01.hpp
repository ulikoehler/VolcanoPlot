// collections_mod bindings — generated part 01
#pragma once
#include "../common.hpp"
namespace vpbind {
inline void collections_mod_001(auto&& colls) {
    colls.def("LineCollection",
        [](const std::vector<std::vector<std::pair<float,float>>>& segs,
           const py::kwargs& kw) {
            std::vector<std::vector<plot::Point2D>> ss;
            ss.reserve(segs.size());
            for (auto& s : segs) {
                std::vector<plot::Point2D> v;
                v.reserve(s.size());
                for (auto& [x, y] : s) v.push_back({x, y});
                ss.push_back(std::move(v));
            }
            auto c = std::make_unique<plot::LineCollection>(
                std::move(ss));
            applyCollStyle(*c, kw);
            PyColl pc; pc.owned = std::move(c);
            return pc;
        },
        py::arg("segments"));
}

inline void collections_mod_002(auto&& colls) {
    colls.def("PolyCollection",
        [](const std::vector<std::vector<std::pair<float,float>>>& verts,
           const py::kwargs& kw) {
            std::vector<std::vector<plot::Point2D>> ps;
            ps.reserve(verts.size());
            for (auto& s : verts) {
                std::vector<plot::Point2D> v;
                v.reserve(s.size());
                for (auto& [x, y] : s) v.push_back({x, y});
                ps.push_back(std::move(v));
            }
            auto c = std::make_unique<plot::PolyCollection>(
                std::move(ps));
            applyCollStyle(*c, kw);
            PyColl pc; pc.owned = std::move(c);
            return pc;
        },
        py::arg("verts"));
}

inline void collections_mod_003(auto&& colls) {
    colls.def("PatchCollection",
        [](const std::vector<PyPatch>& pats, const py::kwargs& kw) {
            std::vector<plot::Patch> ps;
            ps.reserve(pats.size());
            for (auto& pp : pats) ps.push_back(pp.spec);
            auto c = std::make_unique<plot::PatchCollection>(
                std::move(ps));
            applyCollStyle(*c, kw);
            PyColl pc; pc.owned = std::move(c);
            return pc;
        },
        py::arg("patches"));
}

inline void collections_mod_004(auto&& colls) {
    colls.def("CircleCollection",
        [](std::vector<float> radii,
           const std::vector<std::pair<float,float>>& offsets,
           const py::kwargs& kw) {
            std::vector<plot::Point2D> offs;
            for (auto& [x, y] : offsets) offs.push_back({x, y});
            auto c = std::make_unique<plot::CircleCollection>(
                std::move(radii), std::move(offs));
            applyCollStyle(*c, kw);
            PyColl pc; pc.owned = std::move(c);
            return pc;
        },
        py::arg("radii"), py::arg("offsets"));
}

} // namespace vpbind
