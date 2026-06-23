// Config.hpp
#pragma once
#include <string>
#include "Registers.hpp"

struct Config {
    std::string ip = "127.0.0.1";
    int port = 502;
    uint modbus_refresh_seconds = 10;
    uint modbus_save_interval_minutes = 15;
    uint grid_group = 2;
    
    Registers grid_reg;
    Registers pps_reg;
    
    Config();
    
    bool load(const std::string& filename);
    bool save(const std::string& filename) const;
};
