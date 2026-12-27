// text_artists bindings — module registration (generated)
#include "../common.hpp"
#include "text_artists_01.hpp"
#include "text_artists_02.hpp"
#include "text_artists_03.hpp"

namespace vpbind {

void register_text_artists(py::module_& m) {
    auto cls_text_artists_1 = py::class_<PyText>(m, "Text");
    // mpl Text artist (ax.text result; ax.texts children).
    text_artists_001(cls_text_artists_1, m);
    auto cls_text_artists_2 = py::class_<PyTitle>(m, "TitleText");
    // mpl ax.title — Text artist over the axes TitleStyle.
    text_artists_002(cls_text_artists_2);
    auto cls_text_artists_3 = py::class_<PyAnnotation>(m, "Annotation");
    // mpl Annotation — Text subclass returned by ax.annotate. Shares
    // the text/font accessor surface; adds arrow/xy introspection.
    text_artists_003(cls_text_artists_3, m);
    auto cls_text_artists_4 = py::class_<PyQuiver>(m, "Quiver");
    // mpl Quiver artist — reference handle for ax.quiverkey.
    text_artists_004(cls_text_artists_4);
    auto cls_text_artists_5 = py::class_<PyQuiverKey>(m, "QuiverKey");
    // mpl QuiverKey attributes: Q (the quiver), X/Y anchor, U
    // magnitude, label text, angle, labelpos.
    // mpl matplotlib.quiver.QuiverKey (ax.quiverkey result).
    text_artists_005(cls_text_artists_5);
    auto cls_text_artists_6 = py::class_<PyBarbs>(m, "Barbs");
    // mpl matplotlib.quiver.Barbs (ax.barbs result).
    text_artists_006(cls_text_artists_6);
    auto cls_text_artists_7 = py::class_<PyStreamplotSet>(m, "StreamplotSet");
    // mpl StreamplotSet.lines / .arrows — channel artists routing
    // style into the streamplot config.
    // mpl matplotlib.streamplot.StreamplotSet (ax.streamplot result).
    text_artists_007(cls_text_artists_7);
    auto cls_text_artists_8 = py::class_<PyArtist>(m, "Artist");
    // mpl generic Artist — introspection fallback handle.
    text_artists_008(cls_text_artists_8, m);
}

} // namespace vpbind
