#pragma once
#include <string>
#include <vector>

#include "Config.hpp"

struct SQLMeasurement {
    std::string timestamp;
    float pps_power = 0;
    float grid_power = 0;
    float exporting = 0;
    float importing = 0;
    float self_consumption = 0;
    float pps_max_power = 800.f; //инсталирана мощност на фотоволтаика в KW
    float misc_power = 1500; // осветление + сървъри + дребна консумация
    float reactive_power = 0.0f;
    float reactor_power = 8000; // мощност на реактора
    float reactor_loss = 0.15f;
    bool reactor_active = true;
    //std::vector<float> powers;
    void power_distribution();
    void convert_power_to_energy(const Config& config);
};


struct YanitzaMeasurement{
    std::string source_name;
    Registers registers;
    float L_u[3] = {0};
    float L_i[3] = {0};
    float L_pf[3] = {0};
    float P = 0;
    float get_power() const;
};