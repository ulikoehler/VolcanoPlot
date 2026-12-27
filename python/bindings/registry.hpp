// Module registration entry points
#pragma once
#include "prelude.hpp"
namespace vpbind {
void register_figure(py::module_& m);
void register_ticker(py::module_& m);
void register_dates(py::module_& m);
void register_offsetbox(py::module_& m);
void register_tick_artists(py::module_& m);
void register_axis(py::module_& m);
void register_patheffects(py::module_& m);
void register_transforms(py::module_& m);
void register_scale(py::module_& m);
void register_units(py::module_& m);
void register_animation(py::module_& m);
void register_sankey(py::module_& m);
void register_colorbar_submod(py::module_& m);
void register_colors(py::module_& m);
void register_cm(py::module_& m);
void register_path(py::module_& m);
void register_patch_collection(py::module_& m);
void register_table(py::module_& m);
void register_containers(py::module_& m);
void register_spines(py::module_& m);
void register_text_artists(py::module_& m);
void register_image(py::module_& m);
void register_colorbar_class(py::module_& m);
void register_layout(py::module_& m);
void register_legend(py::module_& m);
void register_patches_mod(py::module_& m);
void register_collections_mod(py::module_& m);
void register_events(py::module_& m);
void register_contour(py::module_& m);
void register_tri(py::module_& m);
void register_axes(py::module_& m);
void register_pyplot(py::module_& m);
void register_artist_api(py::module_& m);
void register_submodules_b(py::module_& m);
void register_misc(py::module_& m);
void register_compute(py::module_& m);
} // namespace vpbind
