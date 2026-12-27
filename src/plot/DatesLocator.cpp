// volcano/plot/DatesLocator.cpp — concrete date tick locators
#include "volcano/plot/Dates.hpp"
#include "volcano/plot/Axes.hpp"

#include <algorithm>
#include <cmath>
#include <ctime>
#include <initializer_list>
#include <numeric>
#include <set>
#include "DatesInternal.hpp"

namespace volcano::plot::dates {

// ─── Locators ───────────────────────────────────────────────────────────────

std::vector<double> YearLocator::tickValuesD(double vmin,
                                               double vmax) const {
    auto lo = civilFromNumD(vmin), hi = civilFromNumD(vmax);
    // mpl YearLocator._create_rrule: rrule YEARLY interval=base from
    // dtstart = (base.le(vmin.year), month, day, 00:00) through
    // stop = (base.ge(vmax.year), same m/d) — ticks are NOT clipped
    // to [vmin, vmax]; a boundary year beyond vmax is included.
    int ymin = lo.year / step_ * step_;             // base.le, y ≥ 1
    if (ymin < 1) ymin = 1;
    int ymax = (hi.year + step_ - 1) / step_ * step_; // base.ge
    if (ymax > 9999) ymax = 9999;
    std::vector<double> out;
    for (int y = ymin; y <= ymax; y += step_) {
        std::chrono::year_month_day ymd{std::chrono::year{y},
            std::chrono::month{unsigned(month_)},
            std::chrono::day{unsigned(day_)}};
        if (!ymd.ok()) continue;
        out.push_back(double(std::chrono::sys_days{ymd}
                                 .time_since_epoch().count()));
    }
    if (out.empty()) out = {vmin, vmax};
    return out;
}

std::vector<double> MonthLocator::tickValuesD(double vmin,
                                               double vmax) const {
    auto lo = civilFromNumD(vmin), hi = civilFromNumD(vmax);
    if (!bymonth.empty()) {
        // mpl bymonth set: ticks on `day_` of the listed months.
        std::vector<double> out;
        for (int y = lo.year; y <= hi.year; ++y)
            for (int m : bymonth) {
                std::chrono::year_month_day ymd{
                    std::chrono::year{y},
                    std::chrono::month{unsigned(m)},
                    std::chrono::day{unsigned(day_)}};
                if (!ymd.ok()) continue;
                double t = std::chrono::sys_days{ymd}
                               .time_since_epoch().count();
                if (t >= vmin && t <= vmax) out.push_back(t);
            }
        std::ranges::sort(out);
        if (out.empty()) out = {vmin, vmax};
        return out;
    }
    // mpl rrule MONTHLY interval: months counted from
    // dtstart = vmin - relativedelta(vmax, vmin), ticks on day_.
    const auto sc = civilFromNumD(rruleDtstart(vmin, vmax));
    const int anchor = sc.year * 12 + int(sc.month) - 1;
    const int m0 = lo.year * 12 + int(lo.month) - 1;
    const int m1 = hi.year * 12 + int(hi.month) - 1;
    std::vector<double> out;
    for (int m = m0; m <= m1; ++m) {
        if ((m - anchor) % step_) continue;
        std::chrono::year_month_day ymd{std::chrono::year{m / 12},
            std::chrono::month{unsigned(m % 12 + 1)},
            std::chrono::day{unsigned(day_)}};
        if (!ymd.ok()) continue;
        double t = std::chrono::sys_days{ymd}
                       .time_since_epoch().count();
        if (t >= vmin && t <= vmax) out.push_back(t);
    }
    if (out.empty()) out = {vmin, vmax};
    return out;
}

std::vector<double> WeekdayLocator::tickValuesD(double vmin,
                                               double vmax) const {
    // mpl rrule DAILY interval + byweekday: every `step_`-th day from
    // dtstart, filtered to `weekday_`.
    const int64_t anchor =
        int64_t(std::floor(rruleDtstart(vmin, vmax)));
    const int64_t d0 = int64_t(std::floor(vmin)),
                  d1 = int64_t(std::ceil(vmax));
    std::vector<double> out;
    for (int64_t d = d0; d <= d1; ++d) {
        if ((d - anchor) % step_) continue;
        const auto c = civilFromNumD(double(d));
        if (int(c.weekday) != weekday_) continue;
        if (double(d) >= vmin && double(d) <= vmax)
            out.push_back((d));
    }
    if (out.empty()) out = {vmin, vmax};
    return out;
}

std::vector<double> DayLocator::tickValuesD(double vmin,
                                               double vmax) const {
    std::vector<double> out;
    const int64_t d0 = int64_t(std::floor(vmin)),
                  d1 = int64_t(std::ceil(vmax));
    if (!bymonthday.empty()) {
        // mpl bymonthday set: ticks on matching days-of-month.
        for (int64_t d = d0; d <= d1; ++d) {
            const auto c = civilFromNumD(double(d));
            if (std::ranges::find(bymonthday, int(c.day)) ==
                bymonthday.end())
                continue;
            if (double(d) >= vmin && double(d) <= vmax)
                out.push_back((d));
        }
        if (out.empty()) out = {vmin, vmax};
        return out;
    }
    // mpl rrule DAILY interval: every `step_`-th day from dtstart.
    const int64_t anchor =
        int64_t(std::floor(rruleDtstart(vmin, vmax)));
    for (int64_t d = d0; d <= d1; ++d)
        if ((d - anchor) % step_ == 0 && double(d) >= vmin &&
            double(d) <= vmax)
            out.push_back((d));
    if (out.empty()) out = {vmin, vmax};
    return out;
}

std::vector<double> HourLocator::tickValuesD(double vmin,
                                               double vmax) const {
    std::vector<double> out;
    if (!byhour.empty()) {
        // mpl byhour set: ticks at the listed hours each day.
        const int64_t d0 = int64_t(std::floor(vmin)),
                      d1 = int64_t(std::ceil(vmax));
        for (int64_t d = d0; d <= d1; ++d)
            for (int h : byhour) {
                const double t = double(d) + h / 24.0;
                if (t >= vmin && t <= vmax) out.push_back((t));
            }
        if (out.empty()) out = {vmin, vmax};
        return out;
    }
    // mpl rrule HOURLY interval: every `step_`-th hour from dtstart
    // (absolute hour index), at minute/second 0.
    const int64_t anchor =
        int64_t(std::floor(rruleDtstart(vmin, vmax) * 24.0));
    const int64_t h0 = int64_t(std::floor(double(vmin) * 24.0)),
                  h1 = int64_t(std::ceil(double(vmax) * 24.0));
    for (int64_t h = h0; h <= h1; ++h) {
        if ((h - anchor) % step_) continue;
        const double t = double(h) / 24.0;
        if (t >= vmin && t <= vmax) out.push_back((t));
    }
    if (out.empty()) out = {vmin, vmax};
    return out;
}

std::vector<double> MinuteLocator::tickValuesD(double vmin,
                                               double vmax) const {
    std::vector<double> out;
    if (!byminute.empty()) {
        // mpl byminute set: ticks at the listed minutes each hour.
        const int64_t h0 = int64_t(std::floor(vmin * 24.0f)),
                      h1 = int64_t(std::ceil(vmax * 24.0f));
        for (int64_t h = h0; h <= h1; ++h)
            for (int m : byminute) {
                const double t = (double(h) + m / 60.0) / 24.0;
                if (t >= vmin && t <= vmax) out.push_back((t));
            }
        if (out.empty()) out = {vmin, vmax};
        return out;
    }
    // mpl rrule MINUTELY interval: every `step_`-th minute from
    // dtstart, at second 0.
    const int64_t anchor =
        int64_t(std::floor(rruleDtstart(vmin, vmax) * 1440.0));
    const int64_t m0 = int64_t(std::floor(double(vmin) * 1440.0)),
                  m1 = int64_t(std::ceil(double(vmax) * 1440.0));
    for (int64_t m = m0; m <= m1; ++m) {
        if ((m - anchor) % step_) continue;
        const double t = double(m) / 1440.0;
        if (t >= vmin && t <= vmax) out.push_back((t));
    }
    if (out.empty()) out = {vmin, vmax};
    return out;
}

std::vector<double> SecondLocator::tickValuesD(double vmin,
                                               double vmax) const {
    std::vector<double> out;
    if (!bysecond.empty()) {
        // mpl bysecond set: ticks at the listed seconds each minute.
        const int64_t m0 = int64_t(std::floor(vmin * 1440.0f)),
                      m1 = int64_t(std::ceil(vmax * 1440.0f));
        for (int64_t m = m0; m <= m1; ++m)
            for (int s : bysecond) {
                const double t = (double(m) + s / 60.0) / 1440.0;
                if (t >= vmin && t <= vmax) out.push_back((t));
            }
        if (out.empty()) out = {vmin, vmax};
        return out;
    }
    // mpl rrule SECONDLY interval: every `step_`-th second from
    // dtstart.
    const int64_t anchor =
        int64_t(std::floor(rruleDtstart(vmin, vmax) * 86400.0));
    const int64_t s0 = int64_t(std::floor(double(vmin) * 86400.0)),
                  s1 = int64_t(std::ceil(double(vmax) * 86400.0));
    for (int64_t s = s0; s <= s1; ++s) {
        if ((s - anchor) % step_) continue;
        const double t = double(s) / 86400.0;
        if (t >= vmin && t <= vmax) out.push_back((t));
    }
    if (out.empty()) out = {vmin, vmax};
    return out;
}

std::vector<double> MicrosecondLocator::tickValuesD(double vmin,
                                               double vmax) const {
    // mpl wraps a MultipleLocator over within-day microseconds —
    // ticks where (frac_day * µs_per_day) is a multiple of
    // `step_`, anchored at each midnight.
    std::vector<double> out;
    constexpr double kUsPerDay = 86400.0 * 1e6;
    const double day0 = std::floor(double(vmin));
    const double lo = (double(vmin) - day0) * kUsPerDay,
                 hi = (double(vmax) - day0) * kUsPerDay;
    // mpl MultipleLocator.tick_values on the µs grid:
    //   vmin = edge.ge(lo)*step;  n = (hi - vmin + 0.001*step)//step
    //   locs = vmin - step + arange(n+3)*step
    const double step = double(step_);
    const double d = std::floor(lo / step), m = lo - d * step;
    const double vminE = (std::abs(m / step) < 1e-10 ? d : d + 1) * step;
    const double n = std::floor((hi - vminE + 0.001 * step) / step);
    for (double i = 0; i < n + 3; ++i)
        out.push_back(day0 + (vminE - step + i * step) / kUsPerDay);
    return out;
}

} // namespace volcano::plot::dates
