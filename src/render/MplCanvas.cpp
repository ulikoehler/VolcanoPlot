// volcano/render/MplCanvas.cpp — generic Vulkan canvas for the
// matplotlib backend bridge. See MplCanvas.hpp for the model.
#include "MplCanvasInternal.hpp"
#include "volcano/render/MplCanvas.hpp"
#include "VulkanGpuServices.hpp"

#include <volcano/backend/HeadlessBackend.hpp>
#ifdef VOLCANO_HAVE_SCREEN
#include <volcano/backend/ScreenBackend.hpp>
#endif
#include <volcano/plot/Collections.hpp>  // hatchTriangles
#include <volcano/plot/Stroke.hpp>
#include <volcano/text/MathText.hpp>

#include <algorithm>
#include <cmath>
#include <exception>
#include <variant>


namespace volcano::render {

// ═══ construction / teardown ═══════════════════════════════════════

MplCanvas::MplCanvas(std::unique_ptr<backend::IBackend> backend,
                     bool windowed)
    : backend_(std::move(backend)), windowed_(windowed) {}

std::unique_ptr<MplCanvas>
MplCanvas::headless(uint32_t width, uint32_t height,
                    vk::SampleCountFlagBits samples) {
    backend::BackendDesc d{};
    d.width = width; d.height = height; d.samples = samples;
    d.windowTitle = "volcanoplot-mpl";
    auto b = std::make_unique<backend::HeadlessBackend>(
        d, backend::sharedGpuContext());
    auto c = std::unique_ptr<MplCanvas>(new MplCanvas(std::move(b), false));
    c->initRenderers();
    return c;
}

std::unique_ptr<MplCanvas>
MplCanvas::windowed(uint32_t width, uint32_t height, std::string title,
                    vk::SampleCountFlagBits samples) {
#ifdef VOLCANO_HAVE_SCREEN
    try {
        backend::BackendDesc d{};
        d.width = width; d.height = height; d.samples = samples;
        d.windowTitle = std::move(title);
        auto b = std::make_unique<backend::ScreenBackend>(d);
        auto c = std::unique_ptr<MplCanvas>(
            new MplCanvas(std::move(b), true));
        c->initRenderers();
        return c;
    } catch (const std::exception&) {
        return nullptr;
    }
#else
    (void)width; (void)height; (void)title; (void)samples;
    return nullptr;
#endif
}

void MplCanvas::initRenderers() {
    auto& g = backend_->gpu();
    g.ensureGraphics();
    spine_     = g.createSpineRenderer();
    instFill_  = g.createInstancedPathRenderer();
    instEdge_  = g.createInstancedPathRenderer();
    gpuLine_   = g.createGpuLineRenderer();
    pointR_    = g.createPointRenderer();
    heat_      = g.createHeatmapRenderer();
    g.ensureText();
    text_ = g.createTextRenderer();
    auto& vg = static_cast<render::VulkanGpuServices&>(g);
    maxPointSize_ = vg.maxPointSize();
    inited_ = true;
}

MplCanvas::~MplCanvas() {
    if (backend_) {
        // Let in-flight frames finish before tearing down Vulkan
        // objects held by the renderers.
        auto& vg = static_cast<render::VulkanGpuServices&>(backend_->gpu());
        if (auto dev = vg.device()) dev.waitIdle();
    }
}

void MplCanvas::resize(uint32_t w, uint32_t h) {
    if (!backend_ || (w == 0 || h == 0)) return;
    backend_->resize(w, h);
}

// ═══ frame lifecycle ═══════════════════════════════════════════════

void MplCanvas::beginFrame() {
    ops_.clear();
    clear_ = plot::Color{1, 1, 1, 1};
}

void MplCanvas::endFrame() {
    // GPU pre-pass: tessellate large solid edge strokes on the GPU —
    // CPU stroking dominates replay for ≥~1k-vertex polylines.
    gpuPrepass();
    for (int pass = 0; pass < 2; ++pass) {
        backend_->setClearColor(clear_.r, clear_.g, clear_.b, clear_.a);
        auto cmd = backend_->beginFrame();
        backend_->gpu().beginFrameScratch();
        execute(*cmd);
        backend_->endFrame();
        if (!text_->atlasDirty()) break;
        // New glyphs rasterized mid-pass: re-upload and repaint once.
        text_->syncAtlas();
    }
    ops_.clear();
}

std::vector<uint8_t> MplCanvas::readback() const {
    return backend_ ? backend_->readbackRgba8() : std::vector<uint8_t>{};
}

// ═══ op recording ═══════════════════════════════════════════════════

void MplCanvas::path(std::span<const float> verts,
                     std::span<const uint8_t> codes,
                     plot::Color face, bool fillEvenOdd,
                     plot::Color edge, float lwPx,
                     float dashOffset, std::span<const float> dashSeq,
                     plot::JoinStyle join, plot::CapStyle cap,
                     std::string_view hatch, plot::Color hatchColor,
                     std::optional<plot::Rect2D> clip,
                     std::span<const plot::Point2D> clipRing) {
    PathOp op;
    op.verts.assign(verts.begin(), verts.end());
    op.codes.assign(codes.begin(), codes.end());
    op.face = face; op.fillEvenOdd = fillEvenOdd;
    op.edge = edge; op.lwPx = lwPx;
    op.dashOffset = dashOffset;
    op.dashSeq.assign(dashSeq.begin(), dashSeq.end());
    op.join = join; op.cap = cap;
    op.hatch = hatch;
    op.hatchColor = hatchColor;
    op.clip = clip;
    op.clipRing.assign(clipRing.begin(), clipRing.end());
    ops_.emplace_back(std::move(op));
}

void MplCanvas::image(std::span<const uint8_t> rgba, uint32_t w,
                      uint32_t h, plot::Rect2D dstPx, int interp,
                      std::optional<plot::Rect2D> clip) {
    ImageOp op;
    op.rgba.assign(rgba.begin(), rgba.end());
    op.w = w; op.h = h; op.dst = dstPx; op.interp = interp;
    op.clip = clip;
    ops_.emplace_back(std::move(op));
}

void MplCanvas::text(float x, float y, std::string utf8, float sizePx,
                     plot::Color color, float rotDeg,
                     std::string family, std::string style,
                     std::string weight,
                     std::optional<plot::Rect2D> clip) {
    TextOp op;
    op.x = x; op.y = y; op.text = std::move(utf8);
    op.sizePx = sizePx; op.color = color; op.rotDeg = rotDeg;
    op.family = std::move(family); op.style = std::move(style);
    op.weight = std::move(weight); op.clip = clip;
    ops_.emplace_back(std::move(op));
}

void MplCanvas::mathText(float x, float y, std::string utf8,
                         float sizePx, plot::Color color, float rotDeg,
                         std::string fontset, std::string family,
                         std::string style, std::string weight,
                         std::optional<plot::Rect2D> clip) {
    TextOp op;
    op.x = x; op.y = y; op.text = std::move(utf8);
    op.sizePx = sizePx; op.color = color; op.rotDeg = rotDeg;
    op.math = true; op.fontset = std::move(fontset);
    op.family = std::move(family); op.style = std::move(style);
    op.weight = std::move(weight); op.clip = clip;
    ops_.emplace_back(std::move(op));
}

void MplCanvas::gouraud(float x0, float y0, float x1, float y1,
                        float x2, float y2, plot::Color c0,
                        plot::Color c1, plot::Color c2,
                        std::optional<plot::Rect2D> clip) {
    GouraudOp op;
    op.x[0] = x0; op.y[0] = y0;
    op.x[1] = x1; op.y[1] = y1;
    op.x[2] = x2; op.y[2] = y2;
    op.c[0] = c0; op.c[1] = c1; op.c[2] = c2;
    op.clip = clip;
    ops_.emplace_back(std::move(op));
}

void MplCanvas::tris(std::span<const float> verts,
                     std::span<const float> colors,
                     std::optional<plot::Rect2D> clip) {
    TrisOp op;
    op.verts.assign(verts.begin(), verts.end());
    op.colors.assign(colors.begin(), colors.end());
    op.clip = clip;
    ops_.emplace_back(std::move(op));
}

void MplCanvas::instances(std::span<const float> tplVerts,
                          std::span<const uint8_t> tplCodes,
                          std::span<const float> instXY,
                          std::span<const float> instRGBA,
                          plot::Color uniform,
                          float lwPx, plot::JoinStyle join,
                          plot::CapStyle cap,
                          std::span<const float> edgeRGBA,
                          plot::Color uniformEdge,
                          std::span<const float> instScale,
                          std::optional<plot::Rect2D> clip) {
    InstanceOp op;
    op.tplVerts.assign(tplVerts.begin(), tplVerts.end());
    op.tplCodes.assign(tplCodes.begin(), tplCodes.end());
    op.instXY.assign(instXY.begin(), instXY.end());
    op.instRGBA.assign(instRGBA.begin(), instRGBA.end());
    op.uniform = uniform;
    op.lwPx = lwPx; op.join = join; op.cap = cap;
    op.edgeRGBA.assign(edgeRGBA.begin(), edgeRGBA.end());
    op.uniformEdge = uniformEdge;
    op.instScale.assign(instScale.begin(), instScale.end());
    op.clip = clip;
    ops_.emplace_back(std::move(op));
}

void MplCanvas::points(std::span<const float> xy,
                       std::span<const float> rgba,
                       std::span<const float> sizes,
                       plot::Color uniform,
                       float markerCode, float markerFill,
                       float markerSides, float markerAngle,
                       std::optional<plot::Rect2D> clip) {
    PointsOp op;
    op.xy.assign(xy.begin(), xy.end());
    op.rgba.assign(rgba.begin(), rgba.end());
    op.sizes.assign(sizes.begin(), sizes.end());
    op.uniform = uniform;
    op.code = markerCode; op.fill = markerFill;
    op.sides = markerSides; op.angle = markerAngle;
    op.clip = clip;
    ops_.emplace_back(std::move(op));
}

// ═══ metrics ════════════════════════════════════════════════════════

MplCanvas::TextMetrics
MplCanvas::measureText(std::string_view utf8, float sizePx,
                       const std::string& family,
                       const std::string& style,
                       const std::string& weight) {
    auto fm = text_->faceFor(family, style, weight);
    auto m = text_->measureText(utf8, sizePx / kFontBasePx, fm.face);
    return {m.width, m.height, m.ascent};
}

MplCanvas::TextMetrics
MplCanvas::measureMath(std::string_view utf8, float sizePx,
                       const std::string& fontset,
                       const std::string& family,
                       const std::string& style,
                       const std::string& weight) {
    auto fm = text_->faceFor(family, style, weight);
    float scale = sizePx / kFontBasePx;
    text::MeasureFn measure = [this, scale, f = fm.face](
                                  std::string_view s, float sc) {
        auto m = text_->measureText(s, sc, f);
        return text::TextMeasure{m.width, m.height, m.ascent};
    };
    text::MeasureFn alt;
    if (auto* serif = text_->serifFace())
        alt = [this, serif](std::string_view s, float sc) {
            auto m = text_->measureText(s, sc, serif);
            return text::TextMeasure{m.width, m.height, m.ascent};
        };
    auto lay = text::layoutMathText(utf8, scale, measure,
                                    text::parseMathFontset(fontset), alt);
    return {lay.width, lay.ascent + lay.descent, lay.ascent};
}

// ═══ window interaction ═════════════════════════════════════════════

bool MplCanvas::pollEvents() {
    return backend_ ? backend_->pollEvents() : false;
}
std::vector<backend::InputEvent> MplCanvas::takeEvents() {
    return backend_ ? backend_->takeEvents()
                    : std::vector<backend::InputEvent>{};
}
void MplCanvas::toggleFullscreen() {
    if (backend_) backend_->toggleFullscreen();
}
void MplCanvas::setTitle(std::string_view title) {
    if (backend_) backend_->setWindowTitle(title);
}

} // namespace volcano::render
