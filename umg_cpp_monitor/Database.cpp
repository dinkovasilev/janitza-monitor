
#include <sqlite3.h>
#include <iostream>
#include "Database.hpp"

using namespace fields;

Database::Database(const std::string &db_name) : db_name_(db_name) {}
Database::~Database() {}
Field::Field(std::string name, std::string type) : name{std::move(name)}, type{std::move(type)} {}

bool Database::init()
{
    sqlite3 *db;
    char *err_msg = nullptr;
    int rc = sqlite3_open(db_name_.c_str(), &db);
    if (rc != SQLITE_OK)
    {
        std::cerr << "Неуспешно отваряне на базата: " << sqlite3_errmsg(db) << "\n";
        return false;
    }

    const char *sql =
        "CREATE TABLE IF NOT EXISTS measurements ("
        "id INTEGER PRIMARY KEY AUTOINCREMENT,"
        "timestamp TEXT,"
        "pps_power REAL,"
        "grid_power REAL,"
        "exporting REAL,"
        "importing REAL,"
        "self_consumption REAL,"
        "reactive_power REAL);";

    rc = sqlite3_exec(db, sql, nullptr, nullptr, &err_msg);
    if (rc != SQLITE_OK)
    {
        std::cerr << "Грешка при създаване на таблица: " << err_msg << "\n";
        sqlite3_free(err_msg);
    }

    sqlite3_close(db);
    return true;
}

int Database::insert(const SQLMeasurement &m)
{
    sqlite3 *db;
    int _err = SQLITE_OK;
#define CHECKED_SQL_CALL(x)          \
    do                               \
    {                                \
        if ((_err = x) != SQLITE_OK) \
            return _err;             \
                                     \
    } while (0)

    CHECKED_SQL_CALL(sqlite3_open(db_name_.c_str(), &db));

    const char *sql = R"(INSERT INTO measurements (
            timestamp, 
            pps_power, 
            grid_power, 
            exporting, 
            importing, 
            self_consumption,
            reactive_power) 
            VALUES (?, ?, ?, ?, ?, ?, ?);)";
    sqlite3_stmt *stmt;
    CHECKED_SQL_CALL(sqlite3_prepare_v2(db, sql, -1, &stmt, nullptr));
    int index = 1;
    CHECKED_SQL_CALL(
        sqlite3_bind_text(stmt, index, m.timestamp.c_str(), -1, SQLITE_STATIC)
    );
    index++;
    CHECKED_SQL_CALL(sqlite3_bind_double(stmt, index, m.pps_power));
    index++;
    CHECKED_SQL_CALL(sqlite3_bind_double(stmt, index, m.grid_power));
    index++;
    CHECKED_SQL_CALL(sqlite3_bind_double(stmt, index, m.exporting));
    index++;
    CHECKED_SQL_CALL(sqlite3_bind_double(stmt, index, m.importing));
    index++;
    CHECKED_SQL_CALL(sqlite3_bind_double(stmt, index, m.self_consumption));
    index++;
    CHECKED_SQL_CALL(sqlite3_bind_double(stmt, index, m.reactive_power));

    sqlite3_step(stmt);
    sqlite3_finalize(stmt);
    sqlite3_close(db);
    return 0;
}

std::vector<SQLMeasurement> Database::getLatest(int limit)
{
    sqlite3 *db;
    sqlite3_open(db_name_.c_str(), &db);
    std::vector<SQLMeasurement> data;

    sqlite3_stmt *stmt;

    switch (limit)
    {
    case 0:
    {
        const char *sql_all = "SELECT * FROM measurements ORDER BY id DESC;";
        sqlite3_prepare_v2(db, sql_all, -1, &stmt, nullptr);
        break;
    }

    default:
    {
        const char *sql_limited = R"(SELECT * FROM measurements ORDER BY id DESC LIMIT ?;)";
        sqlite3_prepare_v2(db, sql_limited, -1, &stmt, nullptr);
        sqlite3_bind_int(stmt, 1, limit);
        break;
    }
    }

    while (sqlite3_step(stmt) == SQLITE_ROW)
    {
        SQLMeasurement m = extract_measurement(stmt);
        data.push_back(m);
    }

    sqlite3_finalize(stmt);
    sqlite3_close(db);
    return data;
}

std::vector<SQLMeasurement> Database::getBetween(const std::string &from, const std::string &to)
{
    sqlite3 *db;
    sqlite3_open(db_name_.c_str(), &db);
    std::vector<SQLMeasurement> data;

    const char *sql = "SELECT * FROM measurements WHERE timestamp BETWEEN ? AND ? ORDER BY timestamp ASC;";
    sqlite3_stmt *stmt;
    sqlite3_prepare_v2(db, sql, -1, &stmt, nullptr);
    sqlite3_bind_text(stmt, 1, from.c_str(), -1, SQLITE_STATIC);
    sqlite3_bind_text(stmt, 2, to.c_str(), -1, SQLITE_STATIC);

    while (sqlite3_step(stmt) == SQLITE_ROW)
    {
        SQLMeasurement m = extract_measurement(stmt);
        data.push_back(m);
    }

    sqlite3_finalize(stmt);
    sqlite3_close(db);
    return data;
}

SQLMeasurement Database::getTotals(const std::string &from, const std::string &to)
{
    SQLMeasurement sqlm;
    std::vector<SQLMeasurement> data;
    data = getBetween(from, to);
    for (auto &rec : data)
    {
        sqlm.pps_power += rec.pps_power;
        sqlm.grid_power += rec.grid_power;
        sqlm.exporting += rec.exporting;
        sqlm.importing += rec.importing;
        sqlm.self_consumption += rec.self_consumption;
        sqlm.reactive_power += rec.reactive_power;
    }
    return sqlm;
}

SQLMeasurement Database::getTotals()
{
    SQLMeasurement result{};

    sqlite3 *db;
    if (sqlite3_open(db_name_.c_str(), &db) != SQLITE_OK)
    {
        std::cerr << "Грешка при отваряне на база: " << sqlite3_errmsg(db) << std::endl;
        return result;
    }

    const char *sql = R"(
        SELECT
            SUM(pps_power),
            SUM(grid_power),
            SUM(exporting),
            SUM(importing),
            SUM(self_consumption),
            SUM(reactive_power)
        FROM measurements;
    )";

    sqlite3_stmt *stmt = nullptr;

    if (sqlite3_prepare_v2(db, sql, -1, &stmt, nullptr) == SQLITE_OK)
    {
        if (sqlite3_step(stmt) == SQLITE_ROW)
        {
            result.pps_power = sqlite3_column_double(stmt, 0);
            result.grid_power = sqlite3_column_double(stmt, 1);
            result.exporting = sqlite3_column_double(stmt, 2);
            result.importing = sqlite3_column_double(stmt, 3);
            result.self_consumption = sqlite3_column_double(stmt, 4);
            result.reactive_power = sqlite3_column_double(stmt, 5);
        }
        sqlite3_finalize(stmt);
    }
    else
    {
        std::cerr << "Грешка при prepare: " << sqlite3_errmsg(db) << std::endl;
    }

    sqlite3_close(db);
    return result;
}

int Database::bind_double_vector(sqlite3_stmt *stmt, uint index, std::vector<float> data)
{
    uint loop_index = index;
    for (; loop_index < data.size() + index; loop_index++)
    {
        sqlite3_bind_double(stmt, loop_index, data[loop_index - index]);
    }
    return loop_index + 1;
}

std::vector<float> Database::unbind_double_vector(sqlite3_stmt *stmt, int start_col_index, int stop_col_index)
{
    std::vector<float> range_data;
    for (; start_col_index < stop_col_index; start_col_index++)
    {
        range_data.push_back(sqlite3_column_double(stmt, start_col_index));
    }
    return range_data;
}

SQLMeasurement Database::extract_measurement(sqlite3_stmt *stmt)
{
    SQLMeasurement m;
    m.timestamp = (const char *)sqlite3_column_text(stmt, 1);
    m.pps_power = sqlite3_column_double(stmt, 2);
    m.grid_power = sqlite3_column_double(stmt, 3);
    m.exporting = sqlite3_column_double(stmt, 4);
    m.importing = sqlite3_column_double(stmt, 5);
    m.self_consumption = sqlite3_column_double(stmt, 6);
    m.reactive_power = sqlite3_column_double(stmt, 7);
    // m.powers = unbind_double_vector(stmt, 7, 13);
    return m;
}