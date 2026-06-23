#include <iostream>
#include <thread>
#include <chrono>
#include <atomic>
#include <csignal>
#include <filesystem>
#include <memory>
#include <sstream>
#include <iomanip>

#include "Metronom.hpp"
#include "Measurement.hpp"
#include "Database.hpp"
#include "ModbusClient.hpp"
#include "WebServer.hpp"
#include "Config.hpp"
#include "Log.hpp"
#include "httplib.h"

static constexpr const char* DB_NAME = "data.db";
static constexpr int RETRY_SEC = 10;

// Настройки за health-check цикъла на WebServer
static constexpr int SLEEP_SECONDS = 15;  // пауза между проверки
static constexpr int START_TIMEOUT_STEPS = 5; // колко "стъпки" от по SLEEP_SECONDS да чакаме стартиране

std::atomic<bool> keep_running{true};
std::atomic<bool> restart_webserver{false};

void handle_signal(int signal)
{
    std::cout << "\nSignal received: " << signal << ", shutting down..." << std::endl;
    keep_running = false;
    restart_webserver = true; // подканяме контролера да приключи бързо
}

int main(int argc, char *argv[])
{
    std::signal(SIGINT, handle_signal);  // Ctrl+C
    std::signal(SIGTERM, handle_signal); // kill

    Database db(DB_NAME);
    db.init();

    std::filesystem::path cwd = std::filesystem::current_path();
    std::string logpath = cwd.string() + "/janitzalog";
    tmplog::Logger logger{logpath};
    std::cout << "Logging at " << logpath << std::endl;

    Config config;
    config.load("config.ini");

    if (argc >= 2)
        config.ip = argv[1];
    if (argc >= 3)
        config.port = std::stoi(argv[2]);
    if (argc >= 4)
        config.modbus_refresh_seconds = std::stoi(argv[3]);
    if (argc >= 5)
        config.grid_group = std::stoi(argv[4]);
    config.save("config.ini");

    ModbusClient client(config.ip, config.port);
    // Къси таймаути за 2s тик: бързо „проваляне“ при проблем
    client.setTimeouts(/*net_ms*/1000, /*resp_ms*/200, /*byte_ms*/100);

    // 🧵 Modbus + Averaging, управляван от Metronom
    std::thread averager([&](){
        const int readValueIntervalSec   = config.modbus_refresh_seconds;    // тик на четене
        const int save_period_in_minutes = config.modbus_save_interval_minutes;  // период за запис (мин)
        const int savePeriodSec          = save_period_in_minutes * 60;

        if (readValueIntervalSec <= 0 || save_period_in_minutes <= 0) {
            logger.log("❌ Averager: Невалидни интервали (readValueIntervalSec/periodMin)");
            return;
        }
        if ((savePeriodSec % readValueIntervalSec) != 0) {
            logger.log("❌ Averager: (periodMin*60) не се дели на readValueIntervalSec");
            return;
        }

        using timing::Metronom;
        using timing::SystemClock;
        using timing::Seconds;

        // 1) Котва + steady мост (еднократно изчакване до котвата)
        auto [anchor_sys, bridge] = Metronom::sleep_until_anchor(save_period_in_minutes);
        const Seconds step(readValueIntervalSec);

        // 2) Натрупватели за AVG за целия период
        double sum_grid = 0.0, sum_pps = 0.0;
        int    count_ok = 0;
        auto   periodStart = anchor_sys;

        logger.log(std::string("⏱ Averager started at anchor ")
                   + Metronom::formatLocal(anchor_sys));

        // Постоянна Modbus връзка + backoff при грешка
        modbus_t* ctx = nullptr;
        int backoff_ms = 500;                 // експоненциален backoff, макс 5s
        const int backoff_ms_max = 5000;

        while (keep_running.load(std::memory_order_relaxed)) {
            // стабилно изчакване по steady → получаваме system tick за маркиране/решетка
            auto tick_sys = Metronom::truncateToSecond(bridge.sleepUntilNextAndGetSystem(step));

            // Пер-тик бюджет за I/O (~1500ms) за 2s тик
            auto t0 = std::chrono::steady_clock::now();
            auto deadline = t0 + std::chrono::milliseconds(1500);

            auto time_left_ok = [&](){
                return std::chrono::steady_clock::now() < deadline;
            };

            // 3) Осигуряване на връзка (re-use; reconnect само при нужда)
            if (!ctx) {
                ctx = client.createConnection();
                if (!ctx) {
                    logger.log("⚠️ Modbus connect failed; backing off");
                    std::this_thread::sleep_for(std::chrono::milliseconds(backoff_ms));
                    backoff_ms = std::min(backoff_ms * 2, backoff_ms_max);
                    // пропускаме тика
                } else {
                    backoff_ms = 500; // reset backoff
                }
            }

            bool sample_ok = false;
            if (ctx && time_left_ok()) {
                YanitzaMeasurement photo, grid;
                photo.source_name = "pps";
                photo.registers   = config.pps_reg;
                grid.source_name  = "grid";
                grid.registers    = config.grid_reg;
                for (int i = 0; i < 3; ++i) grid.registers.PF[i] = photo.registers.PF[i];

                bool ok = client.readYanitzaMeasurement(photo, ctx);
                if (ok && time_left_ok()) {
                    ok = client.readYanitzaMeasurement(grid, ctx);
                }

                if (!ok) {
                    logger.log("⚠️ Modbus: грешка при четене; ще reconnect-на следващ тик");
                    client.closeConnection(ctx);
                    ctx = nullptr; // ще опитаме отново на следващия тик (с backoff)
                } else {
                    // вземаме „мощности“ (активни), които ще усредним
                    const double pps_power  = photo.get_power();
                    const double grid_power = grid.get_power();
                    sum_pps  += pps_power;
                    sum_grid += grid_power;
                    ++count_ok;
                    sample_ok = true;
                }
            }

            // Лог за бавни тикове
            auto read_ms = std::chrono::duration_cast<std::chrono::milliseconds>(
                               std::chrono::steady_clock::now() - t0).count();
            if (read_ms > 1200) {
                std::ostringstream oss;
                oss << "⏳ Modbus tick slow: " << read_ms << " ms"
                    << (sample_ok ? " (sample ok)" : " (no sample)");
                logger.log(oss.str());
            }

            // 4) Край на сейф периода?
            if (Metronom::tick_synced(tick_sys, anchor_sys, savePeriodSec)) {
                if (count_ok > 0) {
                    // усредняване на мощностите за периода
                    const double avg_pps  = sum_pps  / count_ok;
                    const double avg_grid = sum_grid / count_ok;

                    // формираме SQLMeasurement за запис
                    SQLMeasurement sql;

                    // край на периода като timestamp (форматиран helper):
                    sql.timestamp = Metronom::formatLocal(tick_sys);

                    sql.pps_power  = static_cast<float>(avg_pps);
                    sql.grid_power = static_cast<float>(avg_grid);
                    sql.power_distribution();

                    // Превръщане в енергия за целия период:
                    // Хак без да променяме API-то: временен Config с продължителност = дължината на периода
                    Config cfg_period = config;
                    cfg_period.modbus_refresh_seconds = savePeriodSec;
                    sql.convert_power_to_energy(cfg_period);

                    if (db.insert(sql) != SQLITE_OK) {
                        logger.log("⚠️ DB: неуспешен запис на усреднен период");
                    } else {
                        std::ostringstream oss;
                        oss << "📊 Period AVG saved: grid=" << avg_grid
                            << ", pps=" << avg_pps
                            << " (samples=" << count_ok << ") ["
                            << Metronom::formatLocal(periodStart)
                            << " → "  << Metronom::formatLocal(tick_sys) << "]";
                        logger.log(oss.str());
                    }
                } else {
                    logger.log("ℹ️ Period ended, but no successful samples in this window.");
                }

                // reset за следващия период
                sum_pps = sum_grid = 0.0;
                count_ok = 0;
                periodStart = tick_sys;
                anchor_sys  += Seconds(savePeriodSec);
            }
        }

        // Чисто затваряне на връзката при спиране
        if (ctx) {
            client.closeConnection(ctx);
            ctx = nullptr;
        }

        logger.log("🛑 Averager thread stopping...");
    });

    // 🧵 WebServer watchdog/controller thread (без detach, с предвидимо restart поведение)
    std::thread webserver_controller([&](){
        auto make_server = [&]() -> std::unique_ptr<WebServer> {
            return std::make_unique<WebServer>(db, config, logger, 8080);
        };

        auto reset_timers = [](int& timeout_steps){
            timeout_steps = START_TIMEOUT_STEPS;
        };

        std::unique_ptr<WebServer> server = make_server();
        std::atomic<bool> finished{false};
        std::atomic<bool> failed_start{false};
        int timeout_steps = START_TIMEOUT_STEPS;

        auto starting_server = [&logger, &failed_start, &finished](WebServer* server) {
            try {
                {
                    std::ostringstream oss;
                    oss<< "Starting web server on port " << server->get_port();
                    logger.log(oss.str());
                }
                bool success = server->run(); // блокира докато сървърът не спре
                failed_start.store(!success, std::memory_order_relaxed);
                if(success){
                    logger.log("Server stopped successfully.");
                } else {
                    logger.log("Server exited with errors.");
                }
            } 
            catch (const std::exception& e) {
                failed_start.store(true, std::memory_order_relaxed);
                logger.log(std::string("❌ WebServer exception: ") + e.what());
            }
            finished.store(true, std::memory_order_relaxed);
        };

        std::thread server_thread{starting_server, server.get()};
        bool server_started = false;

        auto join_server_thread = [&](){
            if (server_thread.joinable()) {
                server_thread.join();
            }
        };

        auto stop_and_join = [&](){
            // молим сървъра да спре и изчакваме нишката му
            server->stop();
            join_server_thread();
        };

        auto restart_server = [&](){
            // гарантирано няма detach; винаги join-ваме преди ново създаване
            stop_and_join();
            // създаваме нов екземпляр
            server = make_server();
            finished.store(false, std::memory_order_relaxed);
            failed_start.store(false, std::memory_order_relaxed);
            reset_timers(timeout_steps);
            server_started = false;
            // стартираме отново нишката
            server_thread = std::thread{starting_server, server.get()};
        };

        while (keep_running.load(std::memory_order_relaxed)) {

            // Ако предишният старт е фейлнал мигновено (run() върнал бързо с грешка)
            if (failed_start.load(std::memory_order_relaxed)) {
                logger.log("WebServer failed to start. Retrying...");
                restart_server();
            }

            // Изчакване сървърът да „се вдигне“ (is_running()), но с горен лимит
            while(!server->is_running() && timeout_steps > 0 && keep_running.load()) {
                logger.log("Waiting for web server to start...");
                std::this_thread::sleep_for(std::chrono::seconds(SLEEP_SECONDS));
                --timeout_steps;
            }
            if(!keep_running.load()) break;

            if (!server->is_running()) {
                // Не успя да тръгне в рамките на таймаута → рестарт опит
                logger.log("WebServer did not start in time. Restarting...");
                restart_server();
                continue; // към следващата итерация
            } else {
                if(!server_started){
                    logger.log("🟢 Server started");
                    server_started = true;
                }
                reset_timers(timeout_steps);
            }

            // периодичен health-check
            std::this_thread::sleep_for(std::chrono::seconds(SLEEP_SECONDS));
            if (!keep_running.load()) break;

            // /api/health проверка
            {
                httplib::Client cli("localhost", 8080);
                cli.set_connection_timeout(2, 0);
                auto res = cli.Get("/api/health");
                if (!res || res->status != 200) {
                    logger.log("❌ WebServer не отговаря! Ще се рестартира.");
                    restart_server();
                    continue;
                }
                // ако искаш позитивен лог – разкоментирай:
                // logger.log("✅ WebServer работи");
            }

            // външен тригер за рестарт
            if (restart_webserver.load(std::memory_order_relaxed)) {
                logger.log("Restart requested. Restarting web server...");
                restart_server();
                restart_webserver.store(false, std::memory_order_relaxed);
            }
        }

        logger.log("Stop requested. Joining server thread...");
        stop_and_join();
        logger.log("Stopped server thread, exiting...");
    });

    // ⏳ Изчакване за shutdown
    if (averager.joinable())
        averager.join();
    if (webserver_controller.joinable())
        webserver_controller.join();

    logger.log("👋 Програмата изключва");
    return 0;
}
