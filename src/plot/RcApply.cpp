// volcano/plot/RcApply.cpp — rcParam key/value dispatch (split from Rc.cpp)
#include "volcano/plot/Rc.hpp"
#include "RcInternal.hpp"

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <fstream>
#include <sstream>

namespace volcano::plot {

size_t applyRcText(FigureStyle& style, std::string_view text) {
    size_t applied = 0;
    size_t pos = 0;
    while (pos <= text.size()) {
        auto nl = text.find('\n', pos);
        auto line = text.substr(pos, nl == std::string_view::npos
                                     ? std::string_view::npos : nl - pos);
        pos = (nl == std::string_view::npos) ? text.size() + 1 : nl + 1;

        line = trim(line);
        if (line.empty() || line[0] == '#') continue;
        auto colon = line.find(':');
        if (colon == std::string_view::npos) continue;
        if (applyRcParam(style, line.substr(0, colon), line.substr(colon + 1)))
            ++applied;
    }
    return applied;
}

// ─── rc ───────────────────────────────────────────────────────────────────

namespace rc {

FigureStyle& params() {
    static FigureStyle p = styles::defaultStyle();
    return p;
}

void rcdefaults() {
    params() = styles::defaultStyle();
}

bool set(std::string_view key, std::string_view value) {
    return applyRcParam(params(), key, value);
}

bool loadFile(const std::string& path) {
    std::ifstream f(path);
    if (!f) return false;
    std::ostringstream ss;
    ss << f.rdbuf();
    std::string content = ss.str();
    return applyRcText(params(), content) > 0;
}

Context::Context() : saved_(params()) {}
Context::Context(const FigureStyle& style) : saved_(params()) {
    params() = style;
}
Context::~Context() { if (active_) params() = saved_; }

} // namespace rc
} // namespace volcano::plot
