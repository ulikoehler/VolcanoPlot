// python/volcanoplot.cpp — pybind11 entry point for the volcanoplot module
//
// The binding surface is split into logical modules under python/bindings/.
#include "bindings/common.hpp"

PYBIND11_MODULE(volcanoplot, m) {
    m.doc() = "VolcanoPlot — Vulkan-accelerated matplotlib-style plotting";

    vpbind::register_figure(m);
    vpbind::register_ticker(m);
    vpbind::register_dates(m);
    vpbind::register_offsetbox(m);
    vpbind::register_tick_artists(m);
    vpbind::register_axis(m);
    vpbind::register_patheffects(m);
    vpbind::register_transforms(m);
    vpbind::register_scale(m);
    vpbind::register_units(m);
    vpbind::register_animation(m);
    vpbind::register_sankey(m);
    vpbind::register_colorbar_submod(m);
    vpbind::register_colors(m);
    vpbind::register_cm(m);
    vpbind::register_path(m);
    vpbind::register_patch_collection(m);
    vpbind::register_table(m);
    vpbind::register_containers(m);
    vpbind::register_spines(m);
    vpbind::register_text_artists(m);
    vpbind::register_image(m);
    vpbind::register_colorbar_class(m);
    vpbind::register_layout(m);
    vpbind::register_legend(m);
    vpbind::register_patches_mod(m);
    vpbind::register_collections_mod(m);
    vpbind::register_events(m);
    vpbind::register_contour(m);
    vpbind::register_tri(m);
    vpbind::register_axes(m);
    vpbind::register_pyplot(m);
    vpbind::register_artist_api(m);
    vpbind::register_submodules_b(m);
    vpbind::register_misc(m);
    vpbind::register_compute(m);
}
