#pragma once
#include <atomic>
#include <functional>
#include <optional>
#include "Metronom.hpp"

struct MeasurementSample {
    double grid_power = 0.0;
    double pps_power  = 0.0;
    bool   ok         = false;
};

class MeasurementAverager {
public:
    using TimePoint = timing::SystemClock::time_point;

    // Инжекции
    // readFn: едно четене на тик → връща проба (ok=false = пропуск)
    std::function<MeasurementSample()> readFn;

    // onPeriod: извиква се при край на периода с усреднените мощности и времеви маркери
    std::function<void(double avg_grid, double avg_pps, TimePoint start, TimePoint end)> onPeriod;

    // Управление
    void requestStop() { stop_.store(true, std::memory_order_relaxed); }

    // Главен цикъл
    void run(int readValueIntervalSec, int periodMin)
    {
        using timing::Metronom;
        using timing::Seconds;

        if (readValueIntervalSec <= 0) throw std::invalid_argument("readValueIntervalSec > 0");
        if (periodMin <= 0)            throw std::invalid_argument("periodMin > 0");

        const int savePeriodSec = periodMin * 60;
        if ((savePeriodSec % readValueIntervalSec) != 0)
            throw std::invalid_argument("(periodMin*60) трябва да се дели на readValueIntervalSec");

        // 1) Котва + steady мост
        auto [anchor_sys, bridge] = Metronom::sleep_until_anchor(periodMin);
        const Seconds step(readValueIntervalSec);

        // 2) Натрупватели за AVG на периода
        double sum_grid = 0.0, sum_pps = 0.0;
        int    count_ok = 0;
        auto   periodStart = anchor_sys;

        // 3) Цикъл
        while (!stop_.load(std::memory_order_relaxed)) {
            // стабилно изчакване по steady; получаваме system tick
            auto tick_sys = Metronom::truncateToSecond(bridge.sleepUntilNextAndGetSystem(step));

            // четене на една проба
            if (readFn) {
                auto s = readFn();
                if (s.ok) {
                    sum_grid += s.grid_power;
                    sum_pps  += s.pps_power;
                    ++count_ok;
                }
            }

            // край на периода?
            if (Metronom::tick_synced(tick_sys, anchor_sys, savePeriodSec)) {
                if (onPeriod) {
                    const double avg_grid = (count_ok > 0) ? (sum_grid / count_ok) : 0.0;
                    const double avg_pps  = (count_ok > 0) ? (sum_pps  / count_ok) : 0.0;
                    onPeriod(avg_grid, avg_pps, periodStart, tick_sys);
                }
                // reset
                sum_grid = sum_pps = 0.0;
                count_ok  = 0;
                periodStart = tick_sys;
                anchor_sys += Seconds(savePeriodSec);
            }
        }
    }

private:
    std::atomic<bool> stop_{false};
};
