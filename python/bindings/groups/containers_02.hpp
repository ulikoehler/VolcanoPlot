// containers bindings — generated part 02
#pragma once
#include "../common.hpp"
namespace vpbind {
inline void containers_007(py::class_<PyQuadMesh>& cls_containers_7) {
    cls_containers_7.def("get_coordinates",
             [](const PyQuadMesh& q) {
                 // mpl returns an (nrows+1, ncols+1, 2) array of mesh
                 // corner coordinates for rectilinear pcolormesh.
                 py::list rows;
                 for (size_t j = 0; j < q.plot->ys().size(); ++j) {
                     py::list row;
                     for (size_t i = 0; i < q.plot->xs().size(); ++i)
                         row.append(py::make_tuple(q.plot->xs()[i],
                                                   q.plot->ys()[j]));
                     rows.append(row);
                 }
                 return rows;
             });
    cls_containers_7.def("get_array",
             [](const PyQuadMesh& q) {
                 // mpl QuadMesh._A keeps the C array's 2D shape.
                 const auto& a = q.plot->array();
                 const size_t nc = q.plot->xs().size() - 1,
                              nr = q.plot->ys().size() - 1;
                 if (nc > 0 && nr > 0 && nr * nc == a.size()) {
                     py::list rows;
                     for (size_t j = 0; j < nr; ++j)
                         rows.append(py::cast(std::vector<float>(
                             a.begin() + j * nc, a.begin() + (j + 1) * nc)));
                     return py::object(rows);
                 }
                 return py::cast(a);
             });
    cls_containers_7.def("set_array",
             [](PyQuadMesh& q, const py::object& a) {
                 // mpl accepts a 2D array matching the mesh shape.
                 if (!a.is_none() && py::isinstance<py::sequence>(a) &&
                     py::len(a) > 0 &&
                     (py::isinstance<py::sequence>(a[0]) ||
                      py::isinstance<py::array>(a[0]))) {
                     std::vector<float> flat;
                     for (const auto& row : toRows(a))
                         flat.insert(flat.end(), row.begin(), row.end());
                     q.plot->setArray(std::move(flat));
                 } else {
                     q.plot->setArray(toFloats(a));
                 }
                 q.plot->touch();
             },
             py::arg("A"));
    cls_containers_7.def("set_clim",
             [](PyQuadMesh& q, const py::object& vmin,
                const py::object& vmax) {
                 q.plot->setClim(
                     vmin.is_none()
                         ? std::nullopt
                         : std::optional<float>(vmin.cast<float>()),
                     vmax.is_none()
                         ? std::nullopt
                         : std::optional<float>(vmax.cast<float>()));
                 q.plot->touch();
             },
             py::arg("vmin") = py::none(), py::arg("vmax") = py::none());
    cls_containers_7.def("set_visible",
             [](PyQuadMesh& q, bool v) {
                 q.plot->visible = v;
                 q.plot->touch();
             });
    cls_containers_7.def("get_visible",
             [](const PyQuadMesh& q) { return q.plot->visible; });
    cls_containers_7.def("remove", [](PyQuadMesh& q) {
                 if (auto o = detachArtist(*q.owner, q.plot))
                     q.owned = std::move(o);
             });
}

} // namespace vpbind
