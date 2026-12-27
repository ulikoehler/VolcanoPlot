// volcano/plot/Dates.cpp — date→num conversion primitives
#include "volcano/plot/Dates.hpp"
#include "volcano/plot/Axes.hpp"

#include <algorithm>
#include <cmath>
#include <ctime>
#include <initializer_list>
#include <numeric>
#include <set>

namespace volcano::plot::dates {

CivilTime civilFromNumD(double days) {
    // Floor-based day+frac decomposition — no second rounding (a
    // symmetric ±0.5s bias corrupts relativedelta-style diffs).
    const double d0 = std::floor(days);
    const std::chrono::sys_days dd{std::chrono::days{int64_t(d0)}};
    std::chrono::year_month_day ymd{dd};
    const double todSecs = (days - d0) * 86400.0;
    // chrono weekday: 0=Sunday → mpl: 0=Monday.
    int wd = (int(std::chrono::weekday{dd}.c_encoding()) + 6) % 7;
    return {int(ymd.year()), unsigned(ymd.month()), unsigned(ymd.day()),
            int(todSecs / 3600), int(std::fmod(todSecs, 3600) / 60),
            std::fmod(todSecs, 60.0), wd};
}

CivilTime civilFromNum(float days) { return civilFromNumD(days); }

std::string strfnum(float days, const char* fmt) {
    auto c = civilFromNum(days);
    std::tm tm{};
    tm.tm_year = c.year - 1900;
    tm.tm_mon = int(c.month) - 1;
    tm.tm_mday = int(c.day);
    tm.tm_hour = c.hour;
    tm.tm_min = c.minute;
    tm.tm_sec = int(c.second);
    char buf[128];
    std::strftime(buf, sizeof(buf), fmt, &tm);
    return buf;
}

} // namespace volcano::plot::dates
