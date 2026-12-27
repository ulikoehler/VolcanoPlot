// volcano/render/VectorWriters.cpp — SVG / PDF / EPS / PGF canvases
// (factory; per-format canvas implementations live in
// VectorWriters{Svg,Pdf,Eps,Pgf}.cpp)
#include "volcano/render/VectorWriters.hpp"
#include "volcano/encode/ImageEncoder.hpp"
#include "volcano/encode/MovieWriter.hpp"  // base64Encode

#ifdef VOLCANO_HAS_ZLIB
#include <zlib.h>
#endif

#include <cmath>
#include <format>
#include <cstdio>
#include <fstream>
#include <sstream>

#include "VectorWritersInternal.hpp"

namespace volcano::render {

std::unique_ptr<VectorCanvas>
vectorCanvas(VectorFormat fmt, float width, float height,
             const VectorOptions& opts) {
    switch (fmt) {
    case VectorFormat::Svg: return makeSvgCanvas(width, height, opts);
    case VectorFormat::Pdf: return makePdfCanvas(width, height, opts);
    case VectorFormat::Eps: return makeEpsCanvas(width, height, opts);
    case VectorFormat::Pgf: return makePgfCanvas(width, height, opts);
    }
    return nullptr;
}

} // namespace volcano::render
