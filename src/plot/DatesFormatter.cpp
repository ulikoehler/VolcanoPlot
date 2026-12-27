// volcano/plot/DatesFormatter.cpp — date tick formatters
#include "volcano/plot/Dates.hpp"
#include "volcano/plot/Axes.hpp"

#include <algorithm>
#include <cmath>
#include <ctime>
#include <initializer_list>
#include <numeric>
#include <set>

namespace volcano::plot::dates {

// ─── Formatters ─────────────────────────────────────────────────────────────

void AutoDateFormatter::setLocs(std::span<const float> locs) {
    if (locs.size() < 2) { scaleDays_ = 1.0f; return; }
    std::vector<float> gaps;
    for (size_t i = 1; i < locs.size(); ++i)
        gaps.push_back(locs[i] - locs[i - 1]);
    std::nth_element(gaps.begin(), gaps.begin() + gaps.size() / 2,
                     gaps.end());
    scaleDays_ = gaps[gaps.size() / 2];
}

std::string AutoDateFormatter::format(float v, int) const {
    float dayFrac = v - std::floor(v);
    // mpl: day-boundary ticks in sub-day scales show the full date.
    if (scaleDays_ < 1.0f && std::abs(dayFrac) < 1e-6f)
        return strfnum(v, "%Y-%m-%d");
    if (scaleDays_ >= 365.0f) return strfnum(v, "%Y");
    if (scaleDays_ >= 28.0f)  return strfnum(v, "%Y-%m");
    if (scaleDays_ >= 1.0f)   return strfnum(v, "%Y-%m-%d");
    if (scaleDays_ >= 1.0f / 1440.0f) return strfnum(v, "%H:%M");
    return strfnum(v, "%H:%M:%S");
}

ConciseDateFormatter::ConciseDateFormatter(
    std::array<const char*, 6> formats,
    std::array<const char*, 6> offsetFormats,
    std::array<const char*, 6> zeroFormats,
    bool showOffset)
    : formats_(formats), offsetFormats_(offsetFormats),
      zeroFormats_(zeroFormats), showOffsetEnabled_(showOffset) {}

void ConciseDateFormatter::setLocs(std::span<const float> locs) {
    locs_.assign(locs.begin(), locs.end());
    showOffset_ = true;
    level_ = 5;
    if (locs.empty()) return;
    offsetBase_ = locs.back();  // mpl: last tick (first if inverted)
    // mpl format_ticks level detection: the coarsest tickdate field
    // that varies across ticks. Fields: year, month, day, hour, min,
    // sec → levels 0..5.
    auto fieldOf = [](const CivilTime& c, int lvl) -> double {
        switch (lvl) {
        case 0: return double(c.year);
        case 1: return double(c.month);
        case 2: return double(c.day);
        case 3: return double(c.hour);
        case 4: return double(c.minute);
        default: return c.second;
        }
    };
    std::vector<CivilTime> cs;
    cs.reserve(locs.size());
    for (float v : locs) cs.push_back(civilFromNumD(v));
    for (int lvl = 5; lvl >= 0; --lvl) {
        std::set<double> u;
        for (auto& c : cs) u.insert(fieldOf(c, lvl));
        if (u.size() > 1) {
            level_ = lvl;
            // If the discriminating values include the "zero" (1 for
            // month/day fields), the offset would be redundant.
            if (lvl < 2 && u.count(1)) showOffset_ = false;
            break;
        }
        if (lvl == 0) level_ = 5;
    }
    // mpl strips the common trailing zeros of '%S.%f' labels so all
    // sub-second labels share the same precision.
    stripZeros_ = 0;
    if (level_ >= 5) {
        int mn = -1;
        for (float v : locs) {
            auto s = secLabel(v);
            auto dot = s.find('.');
            if (dot == std::string::npos) continue;
            int tz = 0;
            for (int i = int(s.size()) - 1;
                 i > int(dot) && s[size_t(i)] == '0'; --i) ++tz;
            if (mn < 0 || tz < mn) mn = tz;
        }
        if (mn > 0) stripZeros_ = mn;
    }
}

std::string ConciseDateFormatter::secLabel(float v) const {
    auto c = civilFromNumD(v);
    // mpl '%S.%f' → "05.123456".
    const int isec = int(c.second);
    const int us = int(std::lround((c.second - isec) * 1e6));
    char buf[32];
    if (us > 0)
        std::snprintf(buf, sizeof(buf), "%02d.%06d", isec, us);
    else
        std::snprintf(buf, sizeof(buf), "%02d.000000", isec);
    std::string s = buf;
    if (stripZeros_ > 0) {
        // Trim up to stripZeros_ trailing zeros, then a trailing '.'.
        size_t n = std::min<size_t>(stripZeros_, s.size());
        s.resize(s.size() - n);
        while (!s.empty() && s.back() == '.') s.pop_back();
    }
    return s;
}

std::string ConciseDateFormatter::format(float v, int) const {
    static const int kZerovals[6] = {0, 1, 1, 0, 0, 0};
    if (level_ < 0 || locs_.empty()) {
        // No setLocs yet: fall back to the median-gap heuristic.
        if (scaleDays_ >= 365.0f)       return strfnum(v, "%Y");
        if (scaleDays_ >= 28.0f)        return strfnum(v, "%b");
        if (scaleDays_ >= 1.0f)         return strfnum(v, "%d");
        if (scaleDays_ >= 1.0f / 24.0f) return strfnum(v, "%H:%M");
        return strfnum(v, "%H:%M:%S");
    }
    auto c = civilFromNumD(v);
    if (level_ >= 5) {
        // mpl: `second == microsecond == 0` → whole-minute boundary.
        if (c.second == 0.0) {
            // mpl zero_formats[5] = '%H:%M'.
            return strfnum(v, zeroFormats_[5]);
        }
        return secLabel(v);
    }
    double field = 0;
    switch (level_) {
    case 0: field = double(c.year);   break;
    case 1: field = double(c.month);  break;
    case 2: field = double(c.day);    break;
    case 3: field = double(c.hour);   break;
    case 4: field = double(c.minute); break;
    }
    const char* f = int(field) == kZerovals[level_]
                        ? zeroFormats_[level_] : formats_[level_];
    return strfnum(v, f);
}

std::string ConciseDateFormatter::offsetText() const {
    if (!showOffsetEnabled_ || !showOffset_ || locs_.empty()) return {};
    if (level_ < 0) return {};
    return strfnum(offsetBase_, offsetFormats_[level_]);
}

} // namespace volcano::plot::dates
