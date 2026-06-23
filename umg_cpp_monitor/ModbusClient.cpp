#include <cstring>
#include <iostream>
#include <iomanip>
#include <sstream>
#include <ctime>
#include <vector>
#include <cerrno>      // за errno
#include <cstdint>     // за uint16_t/uint32_t
#include <cstring>     // за std::memcpy

#include "ModbusClient.hpp"
#include "Measurement.hpp"

size_t strlcpy(char *dst, const char *src, size_t size)
{
    size_t len = strlen(src); // Дължината на оригиналния низ
    if (size > 0)
    {
        size_t copy_len = len >= size ? size - 1 : len;
        memcpy(dst, src, copy_len); // Копиране на част от низа
        dst[copy_len] = '\0';       // Обезпечаване на null терминатор
    }
    return len;
}


ModbusClient::ModbusClient(const std::string &ip, int port)
    : ip_(ip), port_(port) {}

ModbusClient::~ModbusClient() {}

modbus_t *ModbusClient::createConnection() const
{
    modbus_t *ctx = modbus_new_tcp(ip_.c_str(), port_);
    if (!ctx)
    {
        std::cerr << "Неуспешно създаване на modbus контекст\n";
        return nullptr;
    }

    // По подразбиране Janitza е със slave id 1 (ако ти трябва различен - направи го конфигурируемо)
    modbus_set_slave(ctx, 1);

    // Error recovery (ако е достъпен във версията на libmodbus)
#ifdef MODBUS_ERROR_RECOVERY_LINK
    modbus_set_error_recovery(ctx, (modbus_error_recovery_mode)(
        MODBUS_ERROR_RECOVERY_LINK | MODBUS_ERROR_RECOVERY_PROTOCOL));
#endif

    // Настройка на response/byte таймаути
    {
        timeval tv{};
        tv.tv_sec  = resp_timeout_ms_ / 1000;
        tv.tv_usec = (resp_timeout_ms_ % 1000) * 1000;
        modbus_set_response_timeout(ctx, tv.tv_sec, tv.tv_usec);
    }
    {
        timeval tv{};
        tv.tv_sec  = byte_timeout_ms_ / 1000;
        tv.tv_usec = (byte_timeout_ms_ % 1000) * 1000;
        modbus_set_byte_timeout(ctx, tv.tv_sec, tv.tv_usec);
    }

    // Ако библиотеката поддържа network timeout – ползвай го
#if defined(HAVE_MODBUS_SET_NETWORK_TIMEOUT)
    {
        timeval tv{};
        tv.tv_sec  = net_timeout_ms_ / 1000;
        tv.tv_usec = (net_timeout_ms_ % 1000) * 1000;
        modbus_set_network_timeout(ctx, &tv);
    }
#endif

    // Свързване – при офлайн устройство ще върне -1 (вместо да виси)
    if (modbus_connect(ctx) == -1)
    {
        std::cerr << "Грешка при свързване към Janitza: " << modbus_strerror(errno) << "\n";
        modbus_free(ctx);
        return nullptr;
    }

    return ctx;
}

void ModbusClient::closeConnection(modbus_t *ctx) const
{
    if (!ctx) return;
    modbus_close(ctx);
    modbus_free(ctx);
}

bool ModbusClient::readYanitzaMeasurement(YanitzaMeasurement &yanitza, modbus_t *ctx) const
{
    // четене на 32-битов float (2 Modbus регистъра)
    auto read_float = [&](int addr, bool &ok) -> float
    {
        uint16_t regs[2];
        // nb=2 регистъра = 32 бита
        int rc = modbus_read_registers(ctx, addr, 2, regs);
        if (rc != 2) {
            std::cerr << "Modbus грешка при регистър " << addr << ": " << modbus_strerror(errno) << "\n";
            ok = false;
            return -1.0f;
        }

        // Забележка: подредбата на думите (word order) може да варира по устройство.
        // Тук е (hi, lo) -> regs[0] е high word, regs[1] е low word:
        uint32_t raw = (static_cast<uint32_t>(regs[0]) << 16) | regs[1];

        float value;
        std::memcpy(&value, &raw, sizeof(value));
        return value;
    };

    bool ok = true;
    for (size_t i = 0; i < 3; i++)
    {
        yanitza.L_u[i]  = read_float(yanitza.registers.U[i],  ok);
        if (!ok) return false;
        yanitza.L_i[i]  = read_float(yanitza.registers.I[i],  ok);
        if (!ok) return false;
        yanitza.L_pf[i] = read_float(yanitza.registers.PF[i], ok);
        if (!ok) return false;
    }

    yanitza.P = read_float(yanitza.registers.P, ok);
    if (!ok) return false;

    return true;
}