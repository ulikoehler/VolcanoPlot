// artist_api bindings — generated part 01
#pragma once
#include "../common.hpp"
namespace vpbind {
inline void artist_api_001(py::module_& m) {
    // mpl offsetbox artists are full Artists too.
    {
        auto ob = m.attr("offsetbox");
        defArtistAPI<PyTextArea>(ob.attr("TextArea"));
        defArtistAPI<PyDrawingArea>(ob.attr("DrawingArea"));
        defArtistAPI<PyPacker>(ob.attr("PackerBase"));
        defArtistAPI<PyHPacker>(ob.attr("HPacker"));
        defArtistAPI<PyVPacker>(ob.attr("VPacker"));
        defArtistAPI<PyAnchoredOffsetbox>(
            ob.attr("AnchoredOffsetbox"));
        defArtistAPI<PyAnchoredText>(ob.attr("AnchoredText"));
        defArtistAPI<PyAnchoredSizeBar>(ob.attr("AnchoredSizeBar"));
    }
}

inline void artist_api_002(py::class_<PyStyleContext, std::shared_ptr<PyStyleContext>>& cls_artist_api_1) {
    cls_artist_api_1.def("__enter__", &PyStyleContext::enter);
    cls_artist_api_1.def("__exit__", &PyStyleContext::exit);
}

} // namespace vpbind
