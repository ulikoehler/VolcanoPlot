// sankey bindings — generated part 01
#pragma once
#include "../common.hpp"
namespace vpbind {
inline void sankey_001(py::module_& m) {
    // ── mpl matplotlib.sankey ────────────────────────────────────────
    {
        auto sk = m.def_submodule("sankey");
        sk.attr("RIGHT") = 0;
        sk.attr("UP") = 1;
        sk.attr("LEFT") = 2;
        sk.attr("DOWN") = 3;
        py::class_<PySankey, std::shared_ptr<PySankey>>(sk, "Sankey")
            .def(py::init([](const py::object& ax, float scale,
                             const std::string& unit,
                             const std::string& format, float gap,
                             float radius, float shoulder,
                             float offset, float head_angle,
                             float margin, float tolerance,
                             const py::kwargs& kw) {
                     auto s = std::make_shared<PySankey>();
                     s->unit = unit;
                     s->format = format;
                     s->radius = radius;
                     s->shoulder = shoulder;
                     s->offset = offset;
                     s->head_angle = head_angle;
                     s->margin = margin;
                     s->extra = py::dict(kw);
                     PyAxes a;
                     if (ax.is_none()) {
                         // mpl: ax=None → plt.gca().
                         auto gca = py::module_::import("volcanoplot")
                                        .attr("gca");
                         a = gca().cast<PyAxes>();
                     } else {
                         a = ax.cast<PyAxes>();
                     }
                     s->owner = a.owner;
                     s->ax = a.ax;
                     s->axObj = py::cast(a);
                     s->sk = std::make_unique<plot::Sankey>(*a.ax);
                     s->sk->scale = scale;
                     s->scaleKw = scale;
                     // mpl gap is in data units relative to trunk; our
                     // native gap is absolute — keep the kwarg value.
                     s->sk->tolerance = tolerance;
                     (void)gap;
                     return s;
                 }),
                 py::arg("ax") = py::none(), py::arg("scale") = 1.0,
                 py::arg("unit") = "", py::arg("format") = "%G",
                 py::arg("gap") = 0.25, py::arg("radius") = 0.1,
                 py::arg("shoulder") = 0.03, py::arg("offset") = 0.15,
                 py::arg("head_angle") = 100, py::arg("margin") = 0.4,
                 py::arg("tolerance") = 1e-6)
            .def_readwrite("scale", &PySankey::scaleKw)
            .def_readwrite("unit", &PySankey::unit)
            .def_readwrite("format", &PySankey::format)
            .def_readwrite("margin", &PySankey::margin)
            .def_readwrite("radius", &PySankey::radius)
            .def_readwrite("shoulder", &PySankey::shoulder)
            .def_readwrite("offset", &PySankey::offset)
            .def_readwrite("head_angle", &PySankey::head_angle)
            .def_readwrite("ax", &PySankey::axObj)
            .def("add",
                 [](PySankey& s, const std::string& patchlabel,
                    const py::object& flows, const py::object& orients,
                    const py::object& labels, float trunklength,
                    const py::object& pathlengths,
                    const py::object& prior, const py::object& connect,
                    float rotation, const py::kwargs& kw) -> PySankey& {
                     // mpl defaults: flows=None → [1.0, -1.0].
                     std::vector<float> fl;
                     if (flows.is_none()) fl = {1.0f, -1.0f};
                     else fl = toFloats(flows);
                     std::vector<int> ors;
                     if (orients.is_none())
                         ors.assign(fl.size(), 0);
                     else if (py::isinstance<py::int_>(orients))
                         ors.assign(fl.size(), orients.cast<int>());
                     else ors = orients.cast<std::vector<int>>();
                     std::vector<std::string> lbs;
                     if (py::isinstance<py::str>(labels)) {
                         // mpl labels='' → no labels.
                     } else if (!labels.is_none()) {
                         for (auto l : labels)
                             lbs.push_back(
                                 l.is_none()
                                     ? std::string()
                                     : py::str(l).cast<std::string>());
                     }
                     // mpl: orientations/labels broadcast or match.
                     if (!ors.empty() && ors.size() != fl.size())
                         throw py::value_error(
                             "orientations and flows must have "
                             "lengths that are consistent");
                     if (!lbs.empty() && lbs.size() != fl.size())
                         throw py::value_error(
                             "labels and flows must have lengths "
                             "that are consistent");
                     plot::Color col{0.121f, 0.466f, 0.705f, 0.7f};
                     if (kw.contains("facecolor")) {
                         if (auto c = parseColor(kw["facecolor"]);
                             c.a > 0)
                             col = c;
                     } else if (kw.contains("fc")) {
                         if (auto c = parseColor(kw["fc"]); c.a > 0)
                             col = c;
                     }
                     s.sk->patchLabels.push_back(patchlabel);
                     s.sk->add(std::move(fl), std::move(lbs),
                               std::move(ors), col);
                     s.kwlist.emplace_back(
                         py::dict(kw), trunklength, rotation,
                         prior.is_none() ? -1 : prior.cast<int>(),
                         connect.is_none()
                             ? std::pair<int, int>{0, 0}
                             : connect.cast<std::pair<int, int>>());
                     return s;
                 },
                 py::arg("patchlabel") = "",
                 py::arg("flows") = py::none(),
                 py::arg("orientations") = py::none(),
                 py::arg("labels") = "",
                 py::arg("trunklength") = 1.0,
                 py::arg("pathlengths") = py::none(),
                 py::arg("prior") = py::none(),
                 py::arg("connect") = py::none(),
                 py::arg("rotation") = 0.0f,
                 py::return_value_policy::reference_internal)
            .def("finish",
                 [](PySankey& s) {
                     auto diags = s.sk->finish();
                     // mpl sets axis extent + equal aspect.
                     s.ax->setAspectEqual();
                     py::list out;
                     for (auto& d : diags) {
                         py::dict dd;
                         if (d.patch)
                             dd["patch"] = py::cast(
                                 PyPatch{s.owner, s.ax, nullptr,
                                         nullptr, plot::Patch{},
                                         d.patch, py::dict()});
                         else dd["patch"] = py::none();
                         dd["flows"] = py::cast(d.flows);
                         py::list angles;
                         for (auto& a : d.angles)
                             angles.append(a ? py::cast(*a)
                                             : py::none());
                         dd["angles"] = angles;
                         py::list tips;
                         for (auto& t : d.tips)
                             tips.append(
                                 py::make_tuple(t.x, t.y));
                         dd["tips"] = tips;
                         dd["text"] =
                             d.text
                                 ? py::cast(PyText{s.owner, s.ax,
                                                   d.text, py::dict()})
                                 : py::none();
                         py::list texts;
                         for (auto* t : d.texts)
                             texts.append(
                                 t ? py::cast(PyText{s.owner, s.ax, t,
                                                     py::dict()})
                                   : py::none());
                         dd["texts"] = texts;
                         out.append(dd);
                     }
                     return out;
                 });
    }
}

} // namespace vpbind
