// volcano/plot/DatesAutoLocator.cpp — mpl AutoDateLocator scale picker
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

// ─── AutoDateLocator ────────────────────────────────────────────────────────

std::vector<double> AutoDateLocator::tickValuesD(double vmin,
                                               double vmax) const {
    using namespace std::chrono;
    double span = vmax - vmin;
    if (!(span > 0.0f)) return {};

    // mpl get_locator: relativedelta-style decomposition of the range.
    const CivilTime a = civilFromNumD(vmin), b = civilFromNumD(vmax);
    int dY = b.year - a.year, dMo = int(b.month) - int(a.month),
        dD = int(b.day) - int(a.day), dH = b.hour - a.hour,
        dMi = b.minute - a.minute;
    int dS = int(b.second) - int(a.second);
    // Borrow-normalize negative fields (dateutil relativedelta._fix).
    if (dS < 0) { dS += 60; --dMi; }
    if (dMi < 0) { dMi += 60; --dH; }
    if (dH < 0) { dH += 24; --dD; }
    if (dD < 0) {
        const year_month_day prev =
            sys_days{year_month_day{year{b.year}, month{b.month}, day{1}}}
            - days{1};
        dD += int(unsigned(prev.day()));
        --dMo;
    }
    if (dMo < 0) { dMo += 12; --dY; }

    const double numDays = std::floor(double(span));      // tdelta.days
    const double nums[] = {
        double(dY),                                        // years
        dY * 12.0 + dMo,                                   // months
        numDays,                                           // days
        numDays * 24.0 + dH,                               // hours
        (numDays * 24.0 + dH) * 60.0 + dMi,                // minutes
        std::floor(double(span) * kDaySecs),               // seconds
        std::floor(double(span) * kDaySecs * 1e6),         // µs
    };
    const int freqs[] = {Yearly, Monthly, Daily, Hourly,
                         Minutely, Secondly, Microsecondly};
    // mpl `intervald` per frequency (index matches `freqs`).
    static const int ivDailyM[] = {1, 2, 4, 7, 14};
    static const int ivDaily[]  = {1, 2, 3, 7, 14, 21};
    const std::vector<int> intervald[7] = {
        {1, 2, 4, 5, 10, 20, 40, 50, 100, 200, 400, 500,
         1000, 2000, 4000, 5000, 10000},
        {1, 2, 3, 4, 6},
        intervalMultiples ? std::vector<int>(std::begin(ivDailyM),
                                             std::end(ivDailyM))
                          : std::vector<int>(std::begin(ivDaily),
                                             std::end(ivDaily)),
        {1, 2, 3, 4, 6, 12},
        {1, 5, 10, 15, 30},
        {1, 5, 10, 15, 30},
        {1, 2, 5, 10, 20, 50, 100, 200, 500, 1000, 2000, 5000,
         10000, 20000, 50000, 100000, 200000, 500000, 1000000},
    };

    // First frequency with >= minticks range units wins; pick the first
    // interval bounded by maxticks[freq] (mpl get_locator loop).
    int freq = Yearly, interval = 1;
    for (int i = 0; i < 7; ++i) {
        if (nums[i] < double(minticks)) continue;
        freq = freqs[i];
        const int mt = maxticks.count(freq) ? maxticks.at(freq) : 8;
        for (int iv : intervald[i]) {
            interval = iv;
            if (nums[i] <= double(iv) * (mt - 1)) break;
        }
        break;
    }

    auto dayNum = [](int y, unsigned m, unsigned d) {
        // GCC 13 can't parse qualified-id{...} call args in lambdas.
        const std::chrono::sys_days sd{
            std::chrono::year_month_day{std::chrono::year{y},
                                        std::chrono::month{m},
                                        std::chrono::day{d}}};
        return dateToNum(sd);
    };

    switch (freq) {
    case Yearly:
        return YearLocator{interval}.tickValuesD(vmin, vmax);
    case Monthly: {
        if (!intervalMultiples)
            return MonthLocator{interval}.tickValuesD(vmin, vmax);
        // mpl bymonth = range(1,13)[::interval] → months anchored at
        // January, ticks on the 1st (bymonthday=1).
        std::vector<double> out;
        for (int y = a.year; y <= b.year + 1; ++y)
            for (unsigned m = 1; m <= 12; ++m) {
                if ((int(m) - 1) % interval) continue;
                double t = dayNum(y, m, 1);
                if (t >= vmin && t <= vmax) out.push_back(t);
            }
        return out;
    }
    case Daily: {
        if (!intervalMultiples)
            return DayLocator{interval}.tickValuesD(vmin, vmax);
        // mpl bymonthday = range(1,32)[::interval] with specials:
        // interval 7 → {1,8,15,22}, 14 → {1,15}.
        std::vector<int> doms;
        if (interval == 7) doms = {1, 8, 15, 22};
        else if (interval == 14) doms = {1, 15};
        else for (int d = 1; d <= 31; d += interval) doms.push_back(d);
        std::vector<double> out;
        const int64_t d0 = int64_t(std::floor(vmin)),
                      d1 = int64_t(std::ceil(vmax));
        for (int64_t d = d0; d <= d1; ++d) {
            const auto c = civilFromNumD(double(d));
            if (std::ranges::find(doms, int(c.day)) == doms.end())
                continue;
            if (double(d) >= vmin && double(d) <= vmax)
                out.push_back((d));
        }
        if (out.empty()) out = {vmin, vmax};
    return out;
    }
    case Hourly: {
        if (!intervalMultiples)
            return HourLocator{interval}.tickValuesD(vmin, vmax);
        // mpl byhour = range(0,24)[::interval] — hours anchored at
        // midnight, ticks at :00:00.
        HourLocator l{1};
        for (int h = 0; h < 24; h += interval) l.byhour.push_back(h);
        return l.tickValuesD(vmin, vmax);
    }
    case Minutely: {
        if (!intervalMultiples)
            return MinuteLocator{interval}.tickValuesD(vmin, vmax);
        MinuteLocator l{1};
        for (int m = 0; m < 60; m += interval) l.byminute.push_back(m);
        return l.tickValuesD(vmin, vmax);
    }
    case Secondly: {
        if (!intervalMultiples)
            return SecondLocator{interval}.tickValuesD(vmin, vmax);
        SecondLocator l{1};
        for (int s = 0; s < 60; s += interval) l.bysecond.push_back(s);
        return l.tickValuesD(vmin, vmax);
    }
    default:
        return MicrosecondLocator{interval}.tickValuesD(vmin, vmax);
    }
}

} // namespace volcano::plot::dates
