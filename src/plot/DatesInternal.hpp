// volcano/plot/DatesInternal.hpp — helpers shared across Dates*.cpp
#pragma once

#include "volcano/plot/Dates.hpp"

#include <algorithm>
#include <chrono>

namespace volcano::plot::dates {

constexpr float kDaySecs = 86400.0f;

/// mpl RRuleLocator._create_rrule: the rrule `dtstart` is
/// `vmin - relativedelta(vmax, vmin)`.  Returns that anchor as a
/// day number (fractional).  relativedelta field normalization
/// follows dateutil._fix (borrow from the month preceding vmax).
inline double rruleDtstart(double vmin, double vmax) {
    const CivilTime a = civilFromNumD(vmin), b = civilFromNumD(vmax);
    int dY = b.year - a.year, dMo = int(b.month) - int(a.month),
        dD = int(b.day) - int(a.day), dH = b.hour - a.hour,
        dMi = b.minute - a.minute;
    double dS = b.second - a.second;
    if (dS < 0) { dS += 60; --dMi; }
    if (dMi < 0) { dMi += 60; --dH; }
    if (dH < 0) { dH += 24; --dD; }
    if (dD < 0) {
        const std::chrono::year_month_day prev{
            std::chrono::sys_days{std::chrono::year_month_day{
                std::chrono::year{b.year},
                std::chrono::month{b.month},
                std::chrono::day{1}}} - std::chrono::days{1}};
        dD += int(unsigned(prev.day()));
        --dMo;
    }
    if (dMo < 0) { dMo += 12; --dY; }
    // start = vmin - delta: year/month fields first (day clamped
    // like dateutil), then day/time fields.
    int y = a.year - dY;
    int mo = int(a.month) - dMo;
    while (mo < 1) { mo += 12; --y; }
    while (mo > 12) { mo -= 12; ++y; }
    if (y < 1) { y = 1; mo = 1; }
    const auto lastDay = std::chrono::year_month_day_last{
        std::chrono::year{y} / std::chrono::month{unsigned(mo)} /
        std::chrono::last};
    const int day = std::min(int(a.day), int(unsigned(lastDay.day())));
    const std::chrono::sys_days sd{std::chrono::year_month_day{
        std::chrono::year{y}, std::chrono::month{unsigned(mo)},
        std::chrono::day{unsigned(day)}}};
    // start = (a's date − y/mo delta, day clamped) + a's time-of-day
    // − the day/time delta fields.
    return double(sd.time_since_epoch().count()) - dD +
           (a.hour - dH) / 24.0 + (a.minute - dMi) / 1440.0 +
           (a.second - dS) / 86400.0;
}

} // namespace volcano::plot::dates
