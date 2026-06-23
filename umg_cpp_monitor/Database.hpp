#pragma once

#include <vector>
#include <string>
#include <sqlite3.h>
#include "Measurement.hpp"

namespace fields{
#define MEASUREMENT_FIELDS_XMACRO \
    X(timestamp, TEXT) \
    X(G1PWRI1, REAL)   \
    X(G1PWRI2, REAL)   \
    X(G1PWRI3, REAL)   \
    X(G1AVGPWR, REAL)  \
    X(G2PWRI1, REAL)   \
    X(G2PWRI2, REAL)   \
    X(G2PWRI3, REAL)   \
    X(G2AVGPWR, REAL)

struct Field {
    Field(std::string name, const std::string type);
    std::string name;
    std::string type;
};
static std::vector<Field> measurement_fields = {
#define X(name, type) Field{#name, #type},
    MEASUREMENT_FIELDS_XMACRO
#undef X
};
enum MeasurementFieldIndex {
#define X(name, type) name,
    MEASUREMENT_FIELDS_XMACRO
#undef X
    FIELD_COUNT
};
#undef MEASUREMENT_FIELDS_XMACRO
};


class Database {
public:
    Database(const std::string& db_name);
    ~Database();

    bool init();
    int insert(const SQLMeasurement& m);
    int bind_double_vector(sqlite3_stmt* stmt, uint index, std::vector<float> data);
    std::vector<float> unbind_double_vector(sqlite3_stmt* stmt, int start_col_index, int stop_col_index);
    std::vector<SQLMeasurement> getLatest(int limit = 20);
    std::vector<SQLMeasurement> getBetween(const std::string& from, const std::string& to);
    SQLMeasurement getTotals();
    SQLMeasurement getTotals(const std::string& from, const std::string& to);
    SQLMeasurement extract_measurement(sqlite3_stmt* stmt);

private:
    std::string db_name_;
};

