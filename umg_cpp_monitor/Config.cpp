// Config.cpp

#include <fstream>
#include <sstream>
#include <iostream>
#include "Config.hpp"

Config::Config(){
    
    ip = "127.0.0.1";

    port = 502;
    grid_group = 2; 

    pps_reg.I[0] = 1012; pps_reg.I[1] = 1014; pps_reg.I[2] = 1016;
    pps_reg.PF[0] = 1632; pps_reg.PF[1] = 1634; pps_reg.PF[2] = 1636;
    pps_reg.P = 1030;

    grid_reg.I[0] = 2012; grid_reg.I[1] = 2014; grid_reg.I[2] = 2016;
    grid_reg.PF[0] = 2632; grid_reg.PF[1] = 2634; grid_reg.PF[2] = 2636;
    grid_reg.P = 2030;
}

bool Config::load(const std::string &filename)
{
    std::ifstream in(filename);
    if (!in.is_open())
        return false;
    grid_group = 2; // default value;
    std::string line;
    while (std::getline(in, line))
    {
        if (line.find("modbus_ip=") == 0)
        {
            ip = line.substr(10);
        }
        else if (line.find("modbus_port=") == 0)
        {
            port = std::stoi(line.substr(12));
        }
        else if (line.find("refresh_time=") == 0)
        {
            modbus_refresh_seconds = std::stoi(line.substr(13));
        }
        else if (line.find("save_time=") == 0)
        {
            modbus_save_interval_minutes = std::stoi(line.substr(10));
        }
        else if (line.find("grid_group=") == 0)
        {   int g = std::stoi(line.substr(11));
            if (g == 1 || g == 2) grid_group = g;
            else std::cerr << "⚠️ Невалидна стойност за grid_group в INI файла: " << g << "\n";
            
        }
    }
    if (grid_group == 1){
        Registers swap = grid_reg;
        grid_reg = pps_reg;
        pps_reg = swap;
    }
    return true;
}

bool Config::save(const std::string &filename) const
{
    std::ofstream config_ini(filename);
    if (!config_ini.is_open())
        return false;

    config_ini << "modbus_ip=" << ip << "\n";
    config_ini << "modbus_port=" << port << "\n";
    config_ini << "refresh_time=" << modbus_refresh_seconds << "\n";
    config_ini << "grid_group=" << grid_group << "\n";

    return true;
}
