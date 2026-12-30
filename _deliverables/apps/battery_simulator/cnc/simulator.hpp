#pragma once

#include "script_parser.hpp"

#include <battery.h>
#include <chemistry/lithium_particle_simulator.hpp>
#include <optional>
#include <ostream>
#include <random>
#include <string>
#include <vector>

namespace battery_simulator {

struct SimCell {
    battery::Cell cell;
    double soh = 1.0;
    double temperature_c = 25.0;

    explicit SimCell(const battery::Cell& c, double initial_soh, double initial_temperature_c);
};

struct SimPack {
    PackConfig config;
    std::vector<SimCell> cells;
    double ambient_c = 25.0;
    double elapsed_s = 0.0;
    double delivered_wh = 0.0;
    double absorbed_wh = 0.0;
    double throughput_ah = 0.0;
    std::optional<chemistry::LithiumParticleSimulator> particle_simulator;

    int total_cells() const;
    int index(int series, int parallel) const;
    double average_soc() const;
    double min_soc() const;
    double average_soh() const;
    double min_soh() const;
    double average_temperature_c() const;
    double max_temperature_c() const;
    double capacity_ah() const;
    double open_circuit_voltage() const;
    double internal_resistance_ohm() const;
    double terminal_voltage(double current_a) const;
    bool depleted() const;
};

struct ConditionReading {
    std::string status = "OK";
    std::string note = "within limits";
    double terminal_voltage_v = 0.0;
    double max_temperature_c = 0.0;
    double min_soc = 0.0;
};

SimPack create_pack(const PackConfig& config);
void print_header(std::ostream& out, const SimPack& pack, bool csv);
void print_status(std::ostream& out, const SimPack& pack, const std::string& action, double current_a,
                  bool csv, double voltage_ceiling_v, double target_temp_c);
ConditionReading evaluate_conditions(const SimPack& pack, double current_a,
                                     double voltage_ceiling_v, double target_temp_c);
double default_voltage_ceiling_for_pack(const SimPack& pack);
double default_charge_voltage_limit(const SimPack& pack);
void execute_script(const std::vector<ScriptLine>& lines, SimPack& pack, bool csv);

} // namespace battery_simulator
