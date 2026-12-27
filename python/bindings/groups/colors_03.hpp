// colors bindings — generated part 03
#pragma once
#include "../common.hpp"
namespace vpbind {
inline void colors_025(py::module_& m) {
    auto cm = m.def_submodule("colors");
    auto rgbaTuple = [](plot::Color c) {
        return py::make_tuple(c.r, c.g, c.b, c.a);
    };
    // mpl to_rgba input: name/hex/shorthand/Cn/gray strings, "none",
    // (r,g,b[,a]) tuples. Throws on non-color-like input.
    auto toRgba = [](const py::object& c) -> plot::Color {
        if (py::isinstance<py::str>(c)) {
            auto s = c.cast<std::string>();
            if (s == "none" || s == "None")
                return plot::Color::transparent();
        }
        if (!py::isinstance<py::str>(c) &&
            !py::isinstance<py::sequence>(c))
            throw std::invalid_argument("not a color");
        return parseColor(c);
    };
    // mpl keeps float64 precision for tuple inputs; only string
    // colors go through the u8-quantized named/hex tables. Returns
    // (r,g,b,a) as Python floats.
    auto rgbaTupleF64 = [toRgba](const py::object& c) -> py::object {
        if (py::isinstance<py::sequence>(c) &&
            !py::isinstance<py::str>(c)) {
            auto seq = c.cast<std::vector<double>>();
            if (seq.size() < 3 || seq.size() > 4)
                throw std::invalid_argument(
                    "color tuple must be (r,g,b[,a])");
            for (double v : seq)
                if (v < 0.0 || v > 1.0)
                    throw std::invalid_argument(
                        "RGBA values should be within 0-1 range");
            return py::make_tuple(seq[0], seq[1], seq[2],
                                  seq.size() == 4 ? seq[3] : 1.0);
        }
        auto col = toRgba(c);
        return py::make_tuple(static_cast<double>(col.r),
                              static_cast<double>(col.g),
                              static_cast<double>(col.b),
                              static_cast<double>(col.a));
    };
    colors_001(cm, toRgba);
    colors_002(cm, rgbaTupleF64);
    colors_003(cm, rgbaTupleF64);
    colors_004(cm, toRgba);
    colors_005(cm);
    colors_006(cm);
    colors_007(cm, toRgba);
    colors_008(cm, rgbaTupleF64);
    colors_009(cm);
    colors_010(cm);
    // ── Normalize hierarchy ─────────────────────────────────────
    // mpl colors.Normalize is the (concrete) linear norm; the C++
    // abstract base is plot::Normalize. Bind the base under the mpl
    // name with a factory producing NormalizeLinear.
    py::class_<plot::Normalize, std::shared_ptr<plot::Normalize>>
        normCls(cm, "Normalize");
    auto vminKw = [](const py::object& vmin, const py::object& vmax,
                     bool clip, auto n) {
        if (!vmin.is_none()) n->setVmin(vmin.cast<float>());
        if (!vmax.is_none()) n->setVmax(vmax.cast<float>());
        n->setClip(clip);
        return n;
    };
    colors_011(normCls, vminKw);
    normCls.attr("__doc__") =
        "mpl colors.Normalize — data → [0,1] mapping.";
    auto cls_colors_1 = py::class_<plot::NoNorm, plot::Normalize,
               std::shared_ptr<plot::NoNorm>>(cm, "NoNorm");
    // NoNorm: pass-through (values already in [0,1]).
    colors_012(cls_colors_1, vminKw);
    auto cls_colors_2 = py::class_<plot::LogNorm, plot::Normalize,
               std::shared_ptr<plot::LogNorm>>(cm, "LogNorm");
    colors_013(cls_colors_2, vminKw);
    auto cls_colors_3 = py::class_<plot::PowerNorm, plot::Normalize,
               std::shared_ptr<plot::PowerNorm>>(cm, "PowerNorm");
    colors_014(cls_colors_3, vminKw);
    auto cls_colors_4 = py::class_<plot::SymLogNorm, plot::Normalize,
               std::shared_ptr<plot::SymLogNorm>>(cm, "SymLogNorm");
    colors_015(cls_colors_4, vminKw);
    auto cls_colors_5 = py::class_<plot::AsinhNorm, plot::Normalize,
               std::shared_ptr<plot::AsinhNorm>>(cm, "AsinhNorm");
    colors_016(cls_colors_5, vminKw);
    auto cls_colors_6 = py::class_<plot::BoundaryNorm, plot::Normalize,
               std::shared_ptr<plot::BoundaryNorm>>(cm, "BoundaryNorm");
    // mpl BoundaryNorm(boundaries, ncolors, clip=False, *,
    //                  extend='neither').
    colors_017(cls_colors_6);
    auto cls_colors_7 = py::class_<plot::CenteredNorm, plot::Normalize,
               std::shared_ptr<plot::CenteredNorm>>(cm, "CenteredNorm");
    // mpl CenteredNorm(vcenter=0.0, halfrange=None, clip=False).
    colors_018(cls_colors_7);
    auto cls_colors_8 = py::class_<plot::TwoSlopeNorm, plot::Normalize,
               std::shared_ptr<plot::TwoSlopeNorm>>(cm, "TwoSlopeNorm");
    // mpl TwoSlopeNorm(vcenter, vmin=None, vmax=None).
    colors_019(cls_colors_8);
    auto cls_colors_9 = py::class_<plot::FuncNorm, plot::Normalize,
               std::shared_ptr<plot::FuncNorm>>(cm, "FuncNorm");
    // mpl FuncNorm((forward, inverse), vmin=None, vmax=None, clip=False).
    // Callables take a single scalar (mpl calls them on arrays).
    colors_020(cls_colors_9);
    auto cls_colors_10 = py::class_<PyColormap>(cm, "Colormap");
    // ── mpl colors.Colormap + ListedColormap/LinearSegmented ────
    colors_021(cls_colors_10, rgbaTuple);
    colors_022(cm);
    colors_023(cm);
    colors_024(cm);
    // mpl exposes ListedColormap/LinearSegmentedColormap as classes
    // with classmethods (from_list). Bind real Python classes whose
    // __new__ returns the bound Colormap object.
    py::exec(R"PY(
class ListedColormap:
    def __new__(cls, colors, name='from_list', N=None):
        return _lc_ctor(colors, name, N)

class LinearSegmentedColormap:
    def __new__(cls, name, segmentdata, N=256, gamma=1.0):
        return _lsc_ctor(name, segmentdata, N, gamma)
    @classmethod
    def from_list(cls, name, colors, N=None, gamma=1.0):
        return _lsc_from_list(name, colors, N, gamma)
)PY",
             cm.attr("__dict__"));
}

} // namespace vpbind
