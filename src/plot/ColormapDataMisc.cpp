// volcano/plot/ColormapData.cpp — generated colormap stop data
// Sampled at 16 stops from matplotlib 3.10.9 via plt.get_cmap()(linspace(0,1,16)).
#include "volcano/plot/Colormap.hpp"

namespace volcano::plot::colormaps {

const Colormap& prism() {
    static const Colormap cm = { "prism", {
        Color::fromRgba8(255,0,0), Color::fromRgba8(0,1,255), Color::fromRgba8(149,255,0),
        Color::fromRgba8(255,42,0), Color::fromRgba8(70,0,255), Color::fromRgba8(50,233,0),
        Color::fromRgba8(255,149,0), Color::fromRgba8(173,0,196), Color::fromRgba8(0,145,125),
        Color::fromRgba8(255,235,0), Color::fromRgba8(255,0,58), Color::fromRgba8(0,39,240),
        Color::fromRgba8(189,255,0), Color::fromRgba8(255,5,0), Color::fromRgba8(38,0,255),
        Color::fromRgba8(84,255,0),
    }};
    return cm;
}

const Colormap& ocean() {
    static const Colormap cm = { "ocean", {
        Color::fromRgba8(0,128,0), Color::fromRgba8(0,102,17), Color::fromRgba8(0,76,34),
        Color::fromRgba8(0,51,51), Color::fromRgba8(0,25,68), Color::fromRgba8(0,0,85),
        Color::fromRgba8(0,26,102), Color::fromRgba8(0,51,119), Color::fromRgba8(0,77,136),
        Color::fromRgba8(0,102,153), Color::fromRgba8(0,128,170), Color::fromRgba8(51,153,187),
        Color::fromRgba8(102,179,204), Color::fromRgba8(153,204,221), Color::fromRgba8(204,229,238),
        Color::fromRgba8(255,255,255),
    }};
    return cm;
}

const Colormap& gist_earth() {
    static const Colormap cm = { "gist_earth", {
        Color::fromRgba8(0,0,0), Color::fromRgba8(11,23,118), Color::fromRgba8(23,61,121),
        Color::fromRgba8(34,94,124), Color::fromRgba8(45,122,127), Color::fromRgba8(54,135,112),
        Color::fromRgba8(62,145,91), Color::fromRgba8(74,155,70), Color::fromRgba8(111,164,80),
        Color::fromRgba8(142,172,86), Color::fromRgba8(170,179,92), Color::fromRgba8(187,175,97),
        Color::fromRgba8(196,164,111), Color::fromRgba8(215,178,152), Color::fromRgba8(234,207,200),
        Color::fromRgba8(253,251,251),
    }};
    return cm;
}

const Colormap& terrain() {
    static const Colormap cm = { "terrain", {
        Color::fromRgba8(51,51,153), Color::fromRgba8(28,96,198), Color::fromRgba8(6,142,244),
        Color::fromRgba8(0,178,178), Color::fromRgba8(17,207,105), Color::fromRgba8(85,221,119),
        Color::fromRgba8(153,235,133), Color::fromRgba8(221,248,146), Color::fromRgba8(238,233,144),
        Color::fromRgba8(204,190,125), Color::fromRgba8(170,146,107), Color::fromRgba8(136,103,89),
        Color::fromRgba8(153,124,118), Color::fromRgba8(187,168,164), Color::fromRgba8(221,211,209),
        Color::fromRgba8(255,255,255),
    }};
    return cm;
}

const Colormap& gist_stern() {
    static const Colormap cm = { "gist_stern", {
        Color::fromRgba8(0,0,0), Color::fromRgba8(240,17,34), Color::fromRgba8(155,34,68),
        Color::fromRgba8(70,51,102), Color::fromRgba8(68,68,136), Color::fromRgba8(85,85,170),
        Color::fromRgba8(102,102,204), Color::fromRgba8(119,119,238), Color::fromRgba8(136,136,219),
        Color::fromRgba8(153,153,146), Color::fromRgba8(170,170,74), Color::fromRgba8(187,187,2),
        Color::fromRgba8(204,204,63), Color::fromRgba8(221,221,127), Color::fromRgba8(238,238,191),
        Color::fromRgba8(255,255,255),
    }};
    return cm;
}

const Colormap& gnuplot() {
    static const Colormap cm = { "gnuplot", {
        Color::fromRgba8(0,0,0), Color::fromRgba8(66,0,104), Color::fromRgba8(93,1,190),
        Color::fromRgba8(114,2,243), Color::fromRgba8(132,5,254), Color::fromRgba8(147,9,221),
        Color::fromRgba8(161,16,150), Color::fromRgba8(174,26,53), Color::fromRgba8(186,39,0),
        Color::fromRgba8(198,55,0), Color::fromRgba8(208,76,0), Color::fromRgba8(218,101,0),
        Color::fromRgba8(228,131,0), Color::fromRgba8(237,166,0), Color::fromRgba8(246,207,0),
        Color::fromRgba8(255,255,0),
    }};
    return cm;
}

const Colormap& gnuplot2() {
    static const Colormap cm = { "gnuplot2", {
        Color::fromRgba8(0,0,0), Color::fromRgba8(0,0,68), Color::fromRgba8(0,0,136),
        Color::fromRgba8(0,0,204), Color::fromRgba8(13,0,255), Color::fromRgba8(66,0,255),
        Color::fromRgba8(120,0,255), Color::fromRgba8(173,24,231), Color::fromRgba8(226,58,197),
        Color::fromRgba8(255,92,163), Color::fromRgba8(255,126,129), Color::fromRgba8(255,160,95),
        Color::fromRgba8(255,194,61), Color::fromRgba8(255,228,27), Color::fromRgba8(255,255,42),
        Color::fromRgba8(255,255,255),
    }};
    return cm;
}

const Colormap& CMRmap() {
    static const Colormap cm = { "CMRmap", {
        Color::fromRgba8(0,0,0), Color::fromRgba8(20,20,68), Color::fromRgba8(41,38,132),
        Color::fromRgba8(61,38,166), Color::fromRgba8(87,40,183), Color::fromRgba8(128,47,149),
        Color::fromRgba8(173,54,110), Color::fromRgba8(228,60,62), Color::fromRgba8(248,81,28),
        Color::fromRgba8(235,115,8), Color::fromRgba8(230,149,8), Color::fromRgba8(230,183,22),
        Color::fromRgba8(230,207,66), Color::fromRgba8(230,227,121), Color::fromRgba8(241,241,187),
        Color::fromRgba8(255,255,255),
    }};
    return cm;
}

const Colormap& cubehelix() {
    static const Colormap cm = { "cubehelix", {
        Color::fromRgba8(0,0,0), Color::fromRgba8(22,12,31), Color::fromRgba8(26,33,62),
        Color::fromRgba8(22,61,78), Color::fromRgba8(23,90,73), Color::fromRgba8(43,111,57),
        Color::fromRgba8(84,121,47), Color::fromRgba8(135,122,58), Color::fromRgba8(181,121,94),
        Color::fromRgba8(208,126,147), Color::fromRgba8(212,144,198), Color::fromRgba8(202,171,232),
        Color::fromRgba8(193,202,243), Color::fromRgba8(200,228,240), Color::fromRgba8(224,245,240),
        Color::fromRgba8(255,255,255),
    }};
    return cm;
}

const Colormap& brg() {
    static const Colormap cm = { "brg", {
        Color::fromRgba8(0,0,255), Color::fromRgba8(34,0,221), Color::fromRgba8(68,0,187),
        Color::fromRgba8(102,0,153), Color::fromRgba8(136,0,119), Color::fromRgba8(170,0,85),
        Color::fromRgba8(204,0,51), Color::fromRgba8(238,0,17), Color::fromRgba8(238,17,0),
        Color::fromRgba8(204,51,0), Color::fromRgba8(170,85,0), Color::fromRgba8(136,119,0),
        Color::fromRgba8(102,153,0), Color::fromRgba8(68,187,0), Color::fromRgba8(34,221,0),
        Color::fromRgba8(0,255,0),
    }};
    return cm;
}

const Colormap& gist_rainbow() {
    static const Colormap cm = { "gist_rainbow", {
        Color::fromRgba8(255,0,41), Color::fromRgba8(255,51,0), Color::fromRgba8(255,142,0),
        Color::fromRgba8(255,234,0), Color::fromRgba8(184,255,0), Color::fromRgba8(92,255,0),
        Color::fromRgba8(0,255,0), Color::fromRgba8(0,255,91), Color::fromRgba8(0,255,183),
        Color::fromRgba8(0,236,255), Color::fromRgba8(0,143,255), Color::fromRgba8(0,51,255),
        Color::fromRgba8(42,0,255), Color::fromRgba8(134,0,255), Color::fromRgba8(226,0,255),
        Color::fromRgba8(255,0,191),
    }};
    return cm;
}

const Colormap& rainbow() {
    static const Colormap cm = { "rainbow", {
        Color::fromRgba8(128,0,255), Color::fromRgba8(94,53,254), Color::fromRgba8(60,104,249),
        Color::fromRgba8(25,150,243), Color::fromRgba8(8,190,233), Color::fromRgba8(42,221,221),
        Color::fromRgba8(77,243,206), Color::fromRgba8(110,254,190), Color::fromRgba8(144,254,171),
        Color::fromRgba8(178,243,150), Color::fromRgba8(212,221,128), Color::fromRgba8(246,190,104),
        Color::fromRgba8(255,150,79), Color::fromRgba8(255,104,53), Color::fromRgba8(255,53,27),
        Color::fromRgba8(255,0,0),
    }};
    return cm;
}

const Colormap& nipy_spectral() {
    static const Colormap cm = { "nipy_spectral", {
        Color::fromRgba8(0,0,0), Color::fromRgba8(125,0,142), Color::fromRgba8(45,0,164),
        Color::fromRgba8(0,0,221), Color::fromRgba8(0,130,221), Color::fromRgba8(0,164,187),
        Color::fromRgba8(0,170,136), Color::fromRgba8(0,164,0), Color::fromRgba8(0,210,0),
        Color::fromRgba8(0,255,0), Color::fromRgba8(204,249,0), Color::fromRgba8(249,215,0),
        Color::fromRgba8(255,153,0), Color::fromRgba8(244,0,0), Color::fromRgba8(210,0,0),
        Color::fromRgba8(204,204,204),
    }};
    return cm;
}

const Colormap& gist_ncar() {
    static const Colormap cm = { "gist_ncar", {
        Color::fromRgba8(0,0,128), Color::fromRgba8(0,68,72), Color::fromRgba8(0,99,255),
        Color::fromRgba8(0,237,255), Color::fromRgba8(0,250,146), Color::fromRgba8(38,240,0),
        Color::fromRgba8(116,232,0), Color::fromRgba8(178,255,52), Color::fromRgba8(255,248,0),
        Color::fromRgba8(255,206,5), Color::fromRgba8(255,112,6), Color::fromRgba8(255,14,0),
        Color::fromRgba8(241,7,255), Color::fromRgba8(188,80,248), Color::fromRgba8(242,169,244),
        Color::fromRgba8(254,248,254),
    }};
    return cm;
}

} // namespace volcano::plot::colormaps
