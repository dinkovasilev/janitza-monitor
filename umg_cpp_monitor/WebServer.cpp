
#include "httplib.h"
#include "json.hpp"
#include <sstream>
#include <iostream>
#include <fstream>

#include "WebServer.hpp"
#include "Measurement.hpp"
using namespace httplib;
using json = nlohmann::json;

WebServer::WebServer(Database &db, const Config &config, tmplog::Logger& log, int port) : db_(db), config_(config), log{log}, port_(port) {
        httplib::Logger svr_logger = [&log](const Request &req, const Response &)
    {
        static const std::set<std::string> skip_paths = {
        "/api/health", "/favicon.ico", "/main.js", "/logo.png"
        };

        if (skip_paths.find(req.path) == skip_paths.end()) {
        std::ostringstream oss;
        oss << req.method << " " << req.path;
        log.log(oss.str());
        }
    };
    svr.set_logger(svr_logger);
    add_healthcheck();
}
void table_data(std::ostringstream &oss, std::vector<float> data)
{
    for (auto val : data)
    {
        oss << "<td>" << val << "</td>";
    }
}
void table_data(std::ostringstream &oss, std::vector<const char *> data)
{
    for (auto val : data)
    {
        oss << "<td>" << val << "</td>";
    }
}
void table_data(std::ostringstream &oss, std::vector<fields::Field> data)
{
    for (auto &val : data)
    {
        oss << "<td>" << val.name << "</td>";
    }
}

template <typename T>
void table_data(std::ostringstream &oss, T val)
{
    oss << "<td>" << val << "</td>";
}

template <typename T>
void table_head(std::ostringstream &oss, T val)
{
    oss << "<th>" << val << "</th>";
}

std::string render_html(const std::vector<SQLMeasurement> &data)
{
    std::ostringstream oss;
    oss << "<!DOCTYPE html><html><head><meta charset='utf-8'><title>UMG Monitor</title></head><body>";

    // Подготовка за таблица с измервания
    std::ostringstream table_rows;

    // Суми
    float sum_pps = 0, sum_grid = 0, sum_export = 0, sum_import = 0, sum_consumption = 0;

    for (const auto &m : data)
    {
        table_rows << "<tr>";
        table_data(table_rows, m.timestamp);
        table_data(table_rows, m.pps_power);
        table_data(table_rows, m.grid_power);
        table_data(table_rows, m.exporting);
        table_data(table_rows, m.importing);
        table_data(table_rows, m.self_consumption);
        table_rows << "</tr>";

        sum_pps += m.pps_power;
        sum_grid += m.grid_power;
        sum_export += m.exporting;
        sum_import += m.importing;
        sum_consumption += m.self_consumption;
    }

    // === Обобщена таблица ===
    oss << "<h2>Общо за периода</h2><table border='1'>";
    oss << "<tr><th>ФЕЦ</th><th>МРЕЖА</th><th>ПРОДАЖБА</th><th>ПОКУПКА</th><th>ПОТРЕБЛЕНИЕ</th></tr>";
    oss << "<tr style='font-weight:bold; background-color:#f0f0f0'>";
    oss << "<td>" << sum_pps << "</td>";
    oss << "<td>" << sum_grid << "</td>";
    oss << "<td>" << sum_export << "</td>";
    oss << "<td>" << sum_import << "</td>";
    oss << "<td>" << sum_consumption << "</td>";
    oss << "</tr></table><br>";

    // === Измервания ===
    oss << "<h2>Измервания</h2><table border='1'>";
    oss << "<tr>";
    std::vector<const char *> headers = {
        "ДАТА", "ФЕЦ", "МРЕЖА", "ПРОДАЖБА", "ПОКУПКА", "ПОТРЕБЛЕНИЕ"};
    table_data(oss, headers);
    oss << "</tr>";

    // Добавяне на предварително генерираните редове
    oss << table_rows.str();
    oss << "</table></body></html>";

    return oss.str();
}

std::string render_interface_html()
{
    std::ifstream file("static/interface.html");
    if (!file.is_open())
    {
        return "<html><body><h1>Грешка: Не може да се зареди интерфейсът</h1></body></html>";
    }

    std::stringstream buffer;
    buffer << file.rdbuf();
    return buffer.str();
}
void send_file(std::string mimetype, std::ifstream &file, Response &res)
{
    if (!file)
    {
        res.status = 404;
        res.set_content("// file not found\n", mimetype);
        return;
    }
    std::stringstream buffer;
    buffer << file.rdbuf();
    res.set_content(buffer.str(), mimetype);
}
void text_file(std::string path, std::string mimetype, Response &res)
{
    std::ifstream file(path);
    send_file(mimetype, file, res);
}
void binary_file(std::string path, std::string mimetype, Response &res)
{
    std::ifstream file(path, std::ios::binary);
    send_file(mimetype, file, res);
}
int WebServer::get_port() const{
    return port_;
}
void WebServer::server_endpoints(){
    
        // js на заявката от render_interface_html
    svr.Get("/main.js", [&](const Request &, Response &res)
            { text_file("static/main.js", "application/javascript", res); });
    svr.Get("/logo.png", [&](const Request &, Response &res)
            { binary_file("static/logo.png", "image/png", res); });
    // връщане на настройките - засега само честота на запис
    svr.Get("/api/settings", [&](const Request &, Response &res)
            {
        json j;
        j["modbus_refresh_seconds"] = config_.modbus_refresh_seconds;
        res.set_content(j.dump(2), "application/json"); });

    svr.Get(R"(/static/(.*))", [&](const Request &req, Response &res)
            {
                std::string file_path = "static/" + std::string(req.matches[1]);
                text_file(file_path, "text/plain", res); });

    // HTML интерфейс на /
    svr.Get("/", [&](const Request &, Response &res)
            { res.set_content(render_interface_html(), "text/html; charset=utf-8"); });

    svr.Get("/api/totals", [&](const Request &, Response &res)
            {
        auto totals = db_.getTotals();  // нов метод, който връща структура с суми

        json j = {
            {"pps_power", totals.pps_power},
            {"grid_power", totals.grid_power},
            {"exporting", totals.exporting},
            {"importing", totals.importing},
            {"self_consumption", totals.self_consumption},
            {"reactive_power", totals.reactive_power}
        };
        res.set_content(j.dump(2), "application/json"); });

    svr.Get("/api/data", [&](const Request &req, Response &res)
            {
        std::vector<SQLMeasurement> data;

        // 🎯 latest=...
        if (req.has_param("latest")) {
            try {
                int size = std::stoi(req.get_param_value("latest"));
                data = db_.getLatest(size);
            } catch (...) {
                res.status = 400;
                res.set_content("{\"error\": \"invalid latest parameter\"}", "application/json");
                return;
            }
        }
        // 🎯 from=...&to=...
        else if (req.has_param("from") && req.has_param("to")) {
            auto normalize_datetime = [](std::string value, bool is_to) -> std::string {
                std::replace(value.begin(), value.end(), 'T', ' ');

                if (value.size() == 10) {
                    value += is_to ? " 23:59:59" : " 00:00:00";
                } else if (value.size() == 16) {
                    value += is_to ? ":59" : ":00";
                }

                return value;
            };

            std::string from = normalize_datetime(req.get_param_value("from"), false);
            std::string to = normalize_datetime(req.get_param_value("to"), true);

            // 🔒 Проверка: валиден интервал
            if (from > to) {
                res.status = 400;
                res.set_content(R"({"error": "Началната дата не може да е след крайната."})", "application/json");
                return;
            }
            data = db_.getBetween(from, to);
        }
        // ❌ липсващ параметър
        else {
            res.status = 400;
            res.set_content("{\"error\": \"Missing 'latest' или 'from/to' параметри\"}", "application/json");
            return;
        }

        // 🔄 JSON или HTML
        if (req.has_param("format") && req.get_param_value("format") == "json") {
            nlohmann::json j = nlohmann::json::array();
            for (const auto& m : data) {
                j.push_back({
                    {"timestamp", m.timestamp},
                    {"pps_power", m.pps_power},
                    {"grid_power", m.grid_power},
                    {"exporting", m.exporting},
                    {"importing", m.importing},
                    {"self_consumption", m.self_consumption},
                    {"reactive_power", m.reactive_power}
                });
            }
            res.set_content(j.dump(2), "application/json");
        } else {
            res.set_content(render_html(data), "text/html; charset=utf-8");
        } });


}
bool WebServer::run()
{

    server_endpoints();
   
    return svr.listen("0.0.0.0", port_);

}
void WebServer::stop()
{
    svr.stop();
}

void WebServer::add_healthcheck(){
    svr.Get("/api/health", [&](const httplib::Request&, httplib::Response& res) {
        res.set_content(R"({"status":"ok"})", "application/json");
    });
}
bool WebServer::is_running(){
    return svr.is_running();
}
