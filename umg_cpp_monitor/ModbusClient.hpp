#pragma once
#include "/usr/include/modbus/modbus.h"
#include <string>

#include "Measurement.hpp"
#include "Config.hpp"

// Напред декларация (както вече имаш в проекта)
struct YanitzaMeasurement;

class ModbusClient {
public:
    ModbusClient(const std::string& ip, int port);
    ~ModbusClient();

    // По желание: промяна на таймаутите в милисекунди
    void setTimeouts(int net_ms, int resp_ms, int byte_ms) {
        net_timeout_ms_  = net_ms;
        resp_timeout_ms_ = resp_ms;
        byte_timeout_ms_ = byte_ms;
    }

    // Създава нов TCP контекст, задава таймаути и прави connect(). nullptr при грешка.
    modbus_t* createConnection() const;

    // Затваря и освобождава контекста безопасно.
    void closeConnection(modbus_t* ctx) const;

    // Чете всички нужни регистри за една снимка (един източник - grid/pps).
    bool readYanitzaMeasurement(YanitzaMeasurement& yanitza, modbus_t* ctx) const;

private:
    std::string ip_;
    int port_;
    int net_timeout_ms_  = 1500; // connect/socket timeout (ако библиотеката го поддържа)
    int resp_timeout_ms_ = 800;  // timeout за отговор на една заявка
    int byte_timeout_ms_ = 800;  // междубайтова пауза
};
