// volcano/plot/DatesConvert.cpp — units-registry converters
#include "volcano/plot/Dates.hpp"
#include "volcano/plot/Axes.hpp"

#include <algorithm>
#include <cmath>
#include <ctime>
#include <initializer_list>
#include <numeric>
#include <set>

namespace volcano::plot::dates {

// ─── Converters ─────────────────────────────────────────────────────────────

float DateConverter::convert(const std::any& value, Axes*, char) const {
    using namespace std::chrono;
    if (auto* p = std::any_cast<sys_days>(&value))
        return dateToNum(*p);
    if (auto* p = std::any_cast<sys_seconds>(&value))
        return durationToNum(p->time_since_epoch());
    if (auto* p = std::any_cast<sys_time<milliseconds>>(&value))
        return durationToNum(p->time_since_epoch());
    if (auto* p = std::any_cast<sys_time<microseconds>>(&value))
        return durationToNum(p->time_since_epoch());
    if (auto* p = std::any_cast<system_clock::time_point>(&value))
        return durationToNum(p->time_since_epoch());
    return 0.0f;
}

AxisInfo DateConverter::axisInfo(std::string_view, const Axes*) const {
    AxisInfo info;
    info.locator = std::make_shared<AutoDateLocator>();
    info.formatter = std::make_shared<AutoDateFormatter>();
    return info;
}

AxisInfo ConciseDateConverter::axisInfo(std::string_view,
                                        const Axes*) const {
    AxisInfo info;
    info.locator = std::make_shared<AutoDateLocator>();
    info.formatter = std::make_shared<ConciseDateFormatter>();
    return info;
}

float StrCategoryConverter::convert(const std::any& value,
                                    Axes* ax, char axis) const {
    if (!ax) return 0.0f;
    const auto& s = std::any_cast<const std::string&>(value);
    return float(axis == 'y' ? ax->yCategoryIndex(s)
                            : ax->xCategoryIndex(s));
}

AxisInfo StrCategoryConverter::axisInfo(std::string_view which,
                                        const Axes* ax) const {
    AxisInfo info;
    if (!ax) return info;
    const auto& cats = which == "y" ? ax->yCategories()
                                    : ax->xCategories();
    std::vector<float> locs(cats.size());
    std::iota(locs.begin(), locs.end(), 0.0f);
    info.locator = std::make_shared<FixedLocator>(std::move(locs));
    info.formatter = std::make_shared<FixedFormatter>(cats);
    return info;
}

} // namespace volcano::plot::dates
