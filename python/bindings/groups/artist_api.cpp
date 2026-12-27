// artist_api bindings — module registration (generated)
#include "../common.hpp"
#include "artist_api_01.hpp"

namespace vpbind {

void register_artist_api(py::module_& m) {
    // ── Generic mpl Artist surface ────────────────────────────────
    // Fill in the shared Artist methods on every artist handle class.
    // defArtistAPI only registers names the class doesn't already
    // define, so the native implementations above always win.
    defArtistAPI<PyFigure>(m.attr("Figure"));
    defArtistAPI<PyAxes>(m.attr("Axes"));
    defArtistAPI<PyLine2D>(m.attr("Line2D"));
    defArtistAPI<PyCollection>(m.attr("PathCollection"));
    defArtistAPI<PyColl>(m.attr("Collection"));
    defArtistAPI<PyImage>(m.attr("AxesImage"));
    defArtistAPI<PyText>(m.attr("Text"));
    defArtistAPI<PyTitle>(m.attr("TitleText"));
    defArtistAPI<PyAnnotation>(m.attr("Annotation"));
    defArtistAPI<PyPatch>(m.attr("Patch"));
    defArtistAPI<PyLegend>(m.attr("Legend"));
    defArtistAPI<PyTable>(m.attr("Table"));
    defArtistAPI<PyQuiver>(m.attr("Quiver"));
    defArtistAPI<PyArtist>(m.attr("Artist"));
    defArtistAPI<PyContourSet>(m.attr("ContourSet"));
    defArtistAPI<PyAxis>(m.attr("Axis"));
    defArtistAPI<PyTick>(m.attr("Tick"));
    defArtistAPI<PyTickLabel>(m.attr("TickLabel"));
    defArtistAPI<PyTickLine>(m.attr("TickLine"));
    defArtistAPI<PySpine>(m.attr("Spine"));
    defArtistAPI<PyBarContainer>(m.attr("BarContainer"));
    defArtistAPI<PyErrorbarContainer>(m.attr("ErrorbarContainer"));
    defArtistAPI<PyStemContainer>(m.attr("StemContainer"));
    defArtistAPI<PyEventCollection>(m.attr("EventCollection"));
    defArtistAPI<PyQuadMesh>(m.attr("QuadMesh"));
    defArtistAPI<PyInsetIndicator>(m.attr("InsetIndicator"));
    defArtistAPI<PyColorbar>(m.attr("Colorbar"));
    artist_api_001(m);
    // ── mpl ScalarMappable / Collection / AxesImage extras ───────
    defMappableAPI<PyCollection>(m.attr("PathCollection"));
    defMappableAPI<PyColl>(m.attr("Collection"));
    defMappableAPI<PyImage>(m.attr("AxesImage"));
    defMappableAPI<PyContourSet>(m.attr("ContourSet"));
    defMappableAPI<PyQuadMesh>(m.attr("QuadMesh"));
    defCollectionAPI<PyColl>(m.attr("Collection"));
    defCollectionAPI<PyCollection>(m.attr("PathCollection"));
    defAxesImageAPI(m.attr("AxesImage"));
    // Release globals holding py::objects while the interpreter is
    // still alive — static C++ destructors would otherwise decref
    // after Py_Finalize and segfault at exit.
    py::module_::import("atexit").attr("register")(
        py::cpp_function([] {
            gEventCallbacks.clear();
            gFigReg.clear();
            gCurrentFig.reset();
            gRcParams->clear();
        }));
    auto cls_artist_api_1 = py::class_<PyStyleContext, std::shared_ptr<PyStyleContext>>(
        m, "RcContext");
    artist_api_002(cls_artist_api_1);
}

} // namespace vpbind
