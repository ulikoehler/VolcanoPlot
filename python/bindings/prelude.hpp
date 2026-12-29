// Common includes and aliases for the volcanoplot bindings
#pragma once
// python/volcanoplot.cpp — pybind11 bindings for VolcanoPlot
//
// Minimal matplotlib-style surface:
//   import volcanoplot as vp
//   fig = vp.Figure(800, 600, dpi=100)
//   ax = fig.add_axes()
//   ax.plot([0,1,2], [0,1,0], color="C0", label="line")
//   ax.scatter([0,1], [1,0], s=20)
//   fig.savefig("out.png")
#include <pybind11/pybind11.h>
#include <pybind11/stl.h>
#include <pybind11/numpy.h>
#include <pybind11/eval.h>

#include <volcano/backend/Backend.hpp>
#include <volcano/encode/ImageDecoder.hpp>
#include <volcano/encode/MovieWriter.hpp>
#include <volcano/encode/PngEncoder.hpp>
#include <volcano/text/TextRenderer.hpp>
#include <volcano/text/MathText.hpp>
#include <volcano/render/Renderer.hpp>
#include <volcano/render/MplCanvas.hpp>
#include <volcano/plot/Animation.hpp>
#include <volcano/plot/Collections.hpp>
#include <volcano/plot/Plot.hpp>
#include <volcano/plot/Rc.hpp>
#include <volcano/plot/Axes.hpp>
#include <volcano/plot/plots/LinePlot.hpp>
#include <volcano/plot/plots/ScatterPlot.hpp>
#include <volcano/plot/plots/BarPlot.hpp>
#include <volcano/plot/plots/HeatmapPlot.hpp>
#include <volcano/plot/plots/HistPlot.hpp>
#include <volcano/plot/plots/ErrorbarPlot.hpp>
#include <volcano/plot/plots/StemPlot.hpp>
#include <volcano/plot/plots/StepPlot.hpp>
#include <volcano/plot/plots/FillBetweenPlot.hpp>
#include <volcano/plot/plots/ContourPlot.hpp>
#include <volcano/plot/plots/BoxPlot.hpp>
#include <volcano/plot/plots/PcolormeshPlot.hpp>
#include <volcano/plot/plots/PiePlot.hpp>
#include <volcano/plot/plots/StackPlot.hpp>
#include <volcano/plot/plots/HexbinPlot.hpp>
#include <volcano/plot/plots/QuiverPlot.hpp>
#include <volcano/plot/plots/QuiverKeyPlot.hpp>
#include <volcano/plot/plots/StreamPlot.hpp>
#include <volcano/plot/plots/ViolinPlot.hpp>
#include <volcano/plot/plots/Hist2DPlot.hpp>
#include <volcano/plot/plots/SpyPlot.hpp>
#include <volcano/plot/plots/MatshowPlot.hpp>
#include <volcano/plot/plots/PsdPlot.hpp>
#include <volcano/plot/plots/CsdPlot.hpp>
#include <volcano/plot/plots/SpecgramPlot.hpp>
#include <volcano/plot/plots/CoherePlot.hpp>
#include <volcano/plot/plots/XCorrPlot.hpp>
#include <volcano/plot/plots/ECDFPlot.hpp>
#include <volcano/plot/plots/FillPlot.hpp>
#include <volcano/plot/plots/TriplotPlot.hpp>
#include <volcano/plot/plots/TripcolorPlot.hpp>
#include <volcano/plot/plots/TriContourPlot.hpp>
#include <volcano/plot/plots/SpectrumPlot.hpp>
#include <volcano/plot/plots/ReferenceLines.hpp>
#include <volcano/plot/Triangulation.hpp>
#include <volcano/plot/Mlab.hpp>
#include <volcano/plot/Ticks.hpp>
#include <volcano/plot/Annotation.hpp>
#include "../src/render/TickLayout.hpp"
#include <volcano/plot/plots/Plot3D.hpp>
#include <volcano/plot/plots/Scatter3D.hpp>
#include <volcano/plot/plots/Stem3D.hpp>
#include <volcano/plot/plots/SurfacePlot.hpp>
#include <volcano/plot/plots/WireframePlot.hpp>
#include <volcano/plot/plots/Bar3D.hpp>
#include <volcano/plot/plots/VoxelsPlot.hpp>
#include <volcano/plot/plots/TrisurfPlot.hpp>
#include <volcano/plot/plots/Quiver3D.hpp>
#include <volcano/plot/plots/Axes3DPlot.hpp>
#include <volcano/plot/plots/Contour3D.hpp>
#include <volcano/plot/plots/BarbsPlot.hpp>
#include <volcano/plot/plots/BrokenBarHPlot.hpp>
#include <volcano/plot/plots/BarLabelPlot.hpp>
#include <volcano/plot/plots/FigImagePlot.hpp>
#include <volcano/plot/plots/PcolorfastPlot.hpp>
#include <volcano/plot/plots/Errorbar3D.hpp>
#include <volcano/plot/plots/Text3D.hpp>
#include <volcano/plot/plots/NavCubePlot.hpp>
#include <volcano/plot/Specialized.hpp>
#include <volcano/plot/Dates.hpp>
#include <volcano/plot/Widgets.hpp>
#include <volcano/plot/Interaction.hpp>
#include <volcano/plot/Events.hpp>

#include <algorithm>
#include <array>
#include <deque>
#include <cctype>
#include <cmath>
#include <cstring>
#include <filesystem>
#include <format>
#include <numeric>
#include <optional>
#include <ranges>
#include <set>
#include <map>
#include <cfloat>
#include <limits>
#include <fstream>
#include <sstream>
#include <mutex>
#include <atomic>
#include <unistd.h>
#include <unordered_map>

namespace py = pybind11;
using namespace volcano;

