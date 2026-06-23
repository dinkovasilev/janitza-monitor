#include <iostream>

#include "Measurement.hpp"


void SQLMeasurement::convert_power_to_energy(const Config& config){
    float power_to_energy_ratio = static_cast<float>(config.modbus_refresh_seconds) / 3600.0f;
    grid_power *= power_to_energy_ratio;
    pps_power *= power_to_energy_ratio;
    importing *= power_to_energy_ratio;
    exporting *= power_to_energy_ratio;
    self_consumption *= power_to_energy_ratio;
    reactive_power *= power_to_energy_ratio;
}

void SQLMeasurement::power_distribution()
{
    float reactor_active_power = 0.0f;
    if (reactor_active)
        reactor_active_power = reactor_power * reactor_loss;

    // === Случай 1: Внасяне от мрежата ===
    if (grid_power >= 0) {
        importing = grid_power;
        exporting = 0;
        self_consumption = (pps_power > 0) ? pps_power + grid_power : grid_power;
        reactive_power = 0;
        return;
    }

    // === Случай 2: Няма солар и мрежата е отрицателна → реакторна компенсация ===
    if (grid_power < 0 && pps_power <= 0) {
        self_consumption = abs(pps_power) + reactor_active_power + misc_power;
        reactive_power = abs(grid_power);
        importing = 0;
        exporting = 0;

        // Зануляваме, за да не влияят по-нататък
        grid_power = 0;
        pps_power = 0;
        return;
    }

    // === Случай 3: Солар произвежда, износ в мрежата ===
    if (grid_power < 0 && pps_power > 0 && pps_power >= abs(grid_power)) {
        reactive_power = 0;
        importing = 0;
        exporting = abs(grid_power);
        self_consumption = pps_power - abs(grid_power);
        return;
    }

    // === Случай 4: Солар произвежда, но НЕ покрива износа (реактора прекомпенсира) ===
    if (grid_power < 0 && pps_power > 0 && pps_power < abs(grid_power)) {
        reactive_power = abs(grid_power) - pps_power;
        grid_power += reactive_power;
        importing = 0;
        exporting = abs(grid_power);
        self_consumption = 0; // няма активна вътрешна консумация
        return;
    }

    // === Ако не е уловен случай (теоретично не би трябвало да се стигне) ===
    importing = 0;
    exporting = 0;
    self_consumption = 0;
    reactive_power = 0;
}

float YanitzaMeasurement::get_power() const
{
    float power = 0;
    //float power_to_energy_ratio = static_cast<float>(config.modbusdata_refresh_seconds) / 3600;
    float power_sign = 1;

    if (P < 0)
    {
        power_sign = -1;
    }
    // std::cout << " Current power " << P << std::endl;

    for (int i = 0; i < 3; i++)
    {

        if (L_u[i] == 0 || L_i[i] == 0)
        {
            continue;
        }
        power += L_u[i] * L_i[i] * L_pf[i] * power_sign;
    }

    return power; // * power_to_energy_ratio;
}