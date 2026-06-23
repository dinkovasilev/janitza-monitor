#pragma once
#include <chrono>
#include <ctime>
#include <string>
#include <sstream>
#include <iomanip>
#include <thread>

namespace timing {

using SystemClock = std::chrono::system_clock;
using SteadyClock = std::chrono::steady_clock;
using TimePoint   = SystemClock::time_point;
using Seconds     = std::chrono::seconds;

struct Metronom {
    // ---------- базови помощни ----------
    static inline void safe_localtime(const std::time_t* t, std::tm* out) noexcept {
    #ifdef _WIN32
        localtime_s(out, t);
    #else
        localtime_r(t, out);
    #endif
    }

    static inline TimePoint truncateToSecond(TimePoint tp) noexcept {
        return std::chrono::time_point_cast<Seconds>(tp);
    }

    static inline TimePoint alignToNextSecond(TimePoint tp) noexcept {
        auto s = truncateToSecond(tp);
        return (s < tp) ? (s + Seconds(1)) : s;
    }

    static inline TimePoint alignToNextMinute(TimePoint tp) noexcept {
        const auto s          = truncateToSecond(tp);
        const auto total_secs = std::chrono::duration_cast<Seconds>(s.time_since_epoch()).count();
        const auto after_min  = total_secs % 60;
        return s + Seconds(after_min ? (60 - after_min) : 0);
    }

    static inline TimePoint findNextAlignedBoundary(TimePoint now, int periodMin) noexcept {
        now = alignToNextSecond(now);

        if (periodMin > 0 && (60 % periodMin) == 0) {
            std::tm lt{};
            const auto t = SystemClock::to_time_t(now);
            safe_localtime(&t, &lt);

            if (lt.tm_sec == 0 && (lt.tm_min % periodMin) == 0) {
                return now;
            }

            const auto m0 = alignToNextMinute(now);
            const auto t2 = SystemClock::to_time_t(m0);
            std::tm lt2{};
            safe_localtime(&t2, &lt2);

            const int addMin = (periodMin - (lt2.tm_min % periodMin)) % periodMin;
            return m0 + Seconds(addMin * 60);
        }

        return now; // „свободна котва“ (фиксирани секунди)
    }

    static inline bool tick_synced(TimePoint now_s, TimePoint anchor, int stepSec) noexcept {
        const auto diff = std::chrono::duration_cast<Seconds>(now_s - anchor).count();
        return diff >= 0 && (diff % stepSec) == 0;
    }

    static inline std::string formatLocal(TimePoint tp, const char* fmt = "%F %T") {
        const auto t = SystemClock::to_time_t(tp);
        std::tm tm{};
        safe_localtime(&t, &tm);
        std::ostringstream oss;
        oss << std::put_time(&tm, fmt);
        return oss.str();
    }

    // ---------- steady-clock мост ----------
    struct Bridge {
        TimePoint               sys_tick{};
        SteadyClock::time_point steady_tick{};

        static Bridge fromSystemAnchor(TimePoint sys_anchor) {
            const auto now_sys = SystemClock::now();
            const auto now_st  = SteadyClock::now();
            const auto until   = sys_anchor - now_sys;
            const auto steady_anchor = now_st + std::chrono::duration_cast<SteadyClock::duration>(until);
            return { sys_anchor, steady_anchor };
        }

        inline void next(Seconds step) noexcept {
            sys_tick    += step;
            steady_tick += step;
        }

        inline TimePoint sleepUntilNextAndGetSystem(Seconds step) {
            next(step);
            std::this_thread::sleep_until(steady_tick);
            return sys_tick;
        }
    };

    // ---------- ново: изчакване до котва и връщане на steady мост ----------
    struct Anchor {
        TimePoint sys_anchor;
        Bridge    bridge;
    };

    static inline Anchor sleep_until_anchor(int periodMin) {
        auto anchor_sys = findNextAlignedBoundary(SystemClock::now(), periodMin);
        std::this_thread::sleep_until(anchor_sys);
        auto bridge = Bridge::fromSystemAnchor(anchor_sys);
        return { anchor_sys, bridge };
    }
};

} // namespace timing
