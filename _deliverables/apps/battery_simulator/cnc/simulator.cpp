#include "simulator.hpp"

#include <optimization_factory.h>

#include <algorithm>
#include <cmath>
#include <iomanip>
#include <iostream>
#include <map>
#include <numeric>
#include <random>
#include <sstream>
#include <stdexcept>
#include <utility>

namespace battery_simulator {

SimCell::SimCell(const battery::Cell& c, double initial_soh, double initial_temperature_c)
    : cell(c), soh(initial_soh), temperature_c(initial_temperature_c) {
    cell.set_temperature(initial_temperature_c);
}

int SimPack::total_cells() const {
    return config.series * config.parallel;
}

int SimPack::index(int series, int parallel) const {
    return series * config.parallel + parallel;
}

double SimPack::average_soc() const {
    double total = 0.0;
    for (const auto& c : cells) total += c.cell.soc();
    return cells.empty() ? 0.0 : total / static_cast<double>(cells.size());
}

double SimPack::min_soc() const {
    double value = 1.0;
    for (const auto& c : cells) value = std::min(value, c.cell.soc());
    return cells.empty() ? 0.0 : value;
}

double SimPack::average_soh() const {
    double total = 0.0;
    for (const auto& c : cells) total += c.soh;
    return cells.empty() ? 0.0 : total / static_cast<double>(cells.size());
}

double SimPack::min_soh() const {
    double value = 1.0;
    for (const auto& c : cells) value = std::min(value, c.soh);
    return cells.empty() ? 0.0 : value;
}

double SimPack::average_temperature_c() const {
    double total = 0.0;
    for (const auto& c : cells) total += c.temperature_c;
    return cells.empty() ? ambient_c : total / static_cast<double>(cells.size());
}

double SimPack::max_temperature_c() const {
    double value = ambient_c;
    for (const auto& c : cells) value = std::max(value, c.temperature_c);
    return value;
}

double SimPack::capacity_ah() const {
    if (cells.empty()) return 0.0;
    double stage_capacity = 0.0;
    for (int p = 0; p < config.parallel; ++p) {
        const auto& c = cells[index(0, p)];
        stage_capacity += c.cell.capacity_ah() * c.soh;
    }
    return stage_capacity;
}

double SimPack::open_circuit_voltage() const {
    double voltage = 0.0;
    for (int s = 0; s < config.series; ++s) {
        double stage_voltage = 0.0;
        for (int p = 0; p < config.parallel; ++p) {
            stage_voltage += cells[index(s, p)].cell.open_circuit_voltage();
        }
        voltage += stage_voltage / static_cast<double>(config.parallel);
    }
    return voltage;
}

double SimPack::internal_resistance_ohm() const {
    double total = 0.0;
    for (int s = 0; s < config.series; ++s) {
        double conductance = 0.0;
        for (int p = 0; p < config.parallel; ++p) {
            const double r = cells[index(s, p)].cell.internal_resistance();
            if (r > 0.0) conductance += 1.0 / r;
        }
        if (conductance > 0.0) total += 1.0 / conductance;
    }
    return total;
}

double SimPack::terminal_voltage(double current_a) const {
    return std::max(0.0, open_circuit_voltage() - current_a * internal_resistance_ohm());
}

bool SimPack::depleted() const {
    for (const auto& c : cells) {
        if (c.cell.is_depleted() || c.cell.soc() <= 0.0001) return true;
    }
    return false;
}

static battery::Chemistry chemistry_for_cell(const PackConfig& config, int cell_index) {
    const int total = config.series * config.parallel;
    const double position = (static_cast<double>(cell_index) + 0.5) / static_cast<double>(total);
    double cumulative = 0.0;
    for (const auto& item : config.mixture) {
        cumulative += item.second;
        if (position <= cumulative) return item.first;
    }
    return config.mixture.back().first;
}

SimPack create_pack(const PackConfig& config) {
    SimPack pack;
    pack.config = config;
    pack.ambient_c = config.ambient_c;
    pack.cells.reserve(static_cast<std::size_t>(config.series * config.parallel));

    for (int i = 0; i < config.series * config.parallel; ++i) {
        const battery::Chemistry chemistry = chemistry_for_cell(config, i);
        const auto defaults = battery::ChemistryDefaults::for_chemistry(chemistry);
        const double capacity = config.capacity_ah > 0.0 ? config.capacity_ah : defaults.typical_capacity;
        const double resistance =
            config.internal_resistance_ohm > 0.0 ? config.internal_resistance_ohm : defaults.typical_internal_resistance;
        battery::Cell cell("cell_" + std::to_string(i + 1), chemistry, capacity, resistance, config.initial_soc);
        pack.cells.emplace_back(cell, config.initial_soh, config.ambient_c);
    }
    if (config.particle_simulation_enabled) {
        auto particle_config = config.particle_simulation;
        particle_config.initial_soc = pack.average_soc();
        pack.particle_simulator.emplace(std::move(particle_config));
    }
    return pack;
}

void print_header(std::ostream& out, const SimPack& pack, bool csv) {
    if (csv) {
        out << "time_s,action,current_a,terminal_v,open_circuit_v,soc_pct,min_soc_pct,soh_pct,min_soh_pct,"
            << "temp_c,max_temp_c,condition,delivered_wh,absorbed_wh,duration_s";
        if (pack.particle_simulator) {
            out << ",particle_lithium_ions,particle_soc_pct,particle_hops\n";
        } else {
            out << '\n';
        }
        return;
    }

    out << "Battery simulator\n";
    out << "Pack: " << pack.config.label << " " << pack.config.series << "S" << pack.config.parallel << "P"
        << " cells=" << pack.total_cells() << " capacity=" << pack.capacity_ah() << "Ah"
        << " mixture=";
    for (std::size_t i = 0; i < pack.config.mixture.size(); ++i) {
        if (i) out << ",";
        out << chemistry_label(pack.config.mixture[i].first) << ":"
            << std::fixed << std::setprecision(0) << (pack.config.mixture[i].second * 100.0) << "%";
    }
    out << "\n\n";
    out << std::fixed << std::setprecision(2);
    out << "time_s  action      amps     term_v   ocv      soc%    min_soc% soh%    temp_c  max_c   cond   Wh_out  Wh_in\n";
    if (pack.particle_simulator) {
        out << "Particle model: " << pack.particle_simulator->state().lithium_ions << " lithium ions across "
            << pack.particle_simulator->state().materials.size() << " materials\n";
    }
}

ConditionReading evaluate_conditions(const SimPack& pack, double current_a,
                                     double voltage_ceiling_v, double target_temp_c) {
    ConditionReading reading;
    reading.terminal_voltage_v = pack.terminal_voltage(current_a);
    reading.max_temperature_c = pack.max_temperature_c();
    reading.min_soc = pack.min_soc();

    std::vector<std::string> notes;
    if (reading.terminal_voltage_v > voltage_ceiling_v) {
        reading.status = "ALERT";
        notes.push_back("voltage above ceiling");
    } else if (reading.terminal_voltage_v > voltage_ceiling_v * 0.97) {
        reading.status = reading.status == "ALERT" ? "ALERT" : "WARN";
        notes.push_back("voltage near ceiling");
    }
    if (reading.max_temperature_c > target_temp_c) {
        reading.status = "ALERT";
        notes.push_back("temperature above target");
    } else if (reading.max_temperature_c > target_temp_c * 0.95) {
        if (reading.status != "ALERT") reading.status = "WARN";
        notes.push_back("temperature near target");
    }
    if (reading.min_soc < 0.10) {
        if (reading.status != "ALERT") reading.status = "WARN";
        notes.push_back("low SoC");
    }
    reading.note = reading.status == "OK" ? "within limits" : [&notes]() {
        std::ostringstream summary;
        for (std::size_t i = 0; i < notes.size(); ++i) {
            if (i) summary << ';';
            summary << notes[i];
        }
        return summary.str();
    }();
    return reading;
}

double default_voltage_ceiling_for_pack(const SimPack& pack) {
    return pack.config.series *
        battery::ChemistryDefaults::for_chemistry(pack.config.chemistry).max_voltage;
}

double default_charge_voltage_limit(const SimPack& pack) {
    double voltage_limit = 0.0;
    for (int s = 0; s < pack.config.series; ++s) {
        double stage_limit = 0.0;
        for (int p = 0; p < pack.config.parallel; ++p) {
            stage_limit += pack.cells[pack.index(s, p)].cell.max_voltage();
        }
        voltage_limit += stage_limit / static_cast<double>(pack.config.parallel);
    }
    return voltage_limit;
}

double taper_charge_limit(const SimPack& pack, double base_limit_a, double target_temp_c,
                          double voltage_ceiling_v) {
    const double voltage_headroom = voltage_ceiling_v - pack.open_circuit_voltage();
    const double temp_headroom = target_temp_c - pack.max_temperature_c();
    double factor = 1.0;

    if (voltage_headroom <= 0.0) {
        factor = std::min(factor, 0.15);
    } else if (voltage_headroom < voltage_ceiling_v * 0.10) {
        factor = std::min(factor,
            clamp(voltage_headroom / std::max(0.5, voltage_ceiling_v * 0.10), 0.15, 1.0));
    }
    if (temp_headroom <= 0.0) {
        factor = std::min(factor, 0.15);
    } else if (temp_headroom < 5.0) {
        factor = std::min(factor, clamp(temp_headroom / 5.0, 0.15, 1.0));
    }
    return std::max(0.1, base_limit_a * factor);
}

void print_status(std::ostream& out, const SimPack& pack, const std::string& action, double current_a,
                  bool csv, double voltage_ceiling_v, double target_temp_c) {
    const ConditionReading condition =
        evaluate_conditions(pack, current_a, voltage_ceiling_v, target_temp_c);

    if (csv) {
        out << std::fixed << std::setprecision(4)
            << pack.elapsed_s << ','
            << action << ','
            << current_a << ','
            << pack.terminal_voltage(current_a) << ','
            << pack.open_circuit_voltage() << ','
            << pack.average_soc() * 100.0 << ','
            << pack.min_soc() * 100.0 << ','
            << pack.average_soh() * 100.0 << ','
            << pack.min_soh() * 100.0 << ','
            << pack.average_temperature_c() << ','
            << pack.max_temperature_c() << ','
            << condition.status << ':' << condition.note << ','
            << pack.delivered_wh << ','
            << pack.absorbed_wh << ','
            << pack.elapsed_s;
        if (pack.particle_simulator) {
            const auto particle_state = pack.particle_simulator->state();
            std::size_t hops = 0;
            for (const auto& material : particle_state.materials) hops += material.accepted_hops;
            out << ',' << particle_state.lithium_ions << ',' << particle_state.soc * 100.0 << ',' << hops;
        }
        out << '\n';
        return;
    }

    out << std::fixed << std::setprecision(2)
        << std::setw(6) << pack.elapsed_s << "  "
        << std::left << std::setw(10) << action << std::right
        << std::setw(7) << current_a
        << std::setw(9) << pack.terminal_voltage(current_a)
        << std::setw(9) << pack.open_circuit_voltage()
        << std::setw(8) << pack.average_soc() * 100.0
        << std::setw(10) << pack.min_soc() * 100.0
        << std::setw(7) << pack.average_soh() * 100.0
        << std::setw(8) << pack.average_temperature_c()
        << std::setw(7) << pack.max_temperature_c()
        << std::setw(7) << condition.status
        << std::setw(8) << pack.delivered_wh
        << std::setw(7) << pack.absorbed_wh;
    if (pack.particle_simulator) {
        const auto particle_state = pack.particle_simulator->state();
        out << "  particle_soc=" << std::fixed << std::setprecision(2) << particle_state.soc * 100.0
            << "% Li=" << particle_state.lithium_ions;
    }
    out << '\n';
}

static void apply_thermal_and_health(SimPack& pack, double pack_current_a, double seconds) {
    const double current_per_cell = pack.config.parallel > 0
        ? std::fabs(pack_current_a) / static_cast<double>(pack.config.parallel)
        : std::fabs(pack_current_a);
    const double hours = seconds / 3600.0;

    for (auto& sim_cell : pack.cells) {
        const double heat_c = current_per_cell * current_per_cell *
            sim_cell.cell.internal_resistance() * seconds * 0.004;
        const double cooling_c = (sim_cell.temperature_c - pack.ambient_c) *
            (1.0 - std::exp(-seconds / 900.0));
        sim_cell.temperature_c += heat_c - cooling_c;
        sim_cell.temperature_c = std::max(pack.ambient_c - 5.0, sim_cell.temperature_c);
        sim_cell.cell.set_temperature(sim_cell.temperature_c);

        const double c_rate = sim_cell.cell.capacity_ah() > 0.0
            ? current_per_cell / sim_cell.cell.capacity_ah()
            : 0.0;
        const double temp_penalty =
            std::max(0.0, sim_cell.temperature_c - 35.0) * 0.000002 * hours;
        const double cycle_penalty = c_rate * hours * 0.00003;
        sim_cell.soh = clamp(sim_cell.soh - temp_penalty - cycle_penalty, 0.50, 1.0);
    }
}

static void advance_pack(SimPack& pack, const std::string& action, double current_a,
                         double duration_s, double step_s, bool stop_on_empty, bool csv) {
    if (duration_s < 0.0) throw std::runtime_error("duration_s must be non-negative");
    if (step_s <= 0.0) throw std::runtime_error("step_s must be positive");

    double remaining = duration_s;
    while (remaining > 1e-9) {
        const double dt = std::min(step_s, remaining);
        if (action == "discharge") {
            const double current_per_cell = current_a / static_cast<double>(pack.config.parallel);
            for (auto& sim_cell : pack.cells) {
                pack.delivered_wh += sim_cell.cell.discharge(current_per_cell, dt);
            }
            pack.throughput_ah += current_a * dt / 3600.0;
        } else if (action == "charge") {
            const double current_per_cell = current_a / static_cast<double>(pack.config.parallel);
            for (auto& sim_cell : pack.cells) {
                pack.absorbed_wh += sim_cell.cell.charge(current_per_cell, dt);
            }
            pack.throughput_ah += current_a * dt / 3600.0;
        }

        apply_thermal_and_health(pack, action == "charge" ? -current_a : current_a, dt);
        if (pack.particle_simulator) pack.particle_simulator->advance(pack.average_soc());
        pack.elapsed_s += dt;
        print_status(std::cout, pack, action,
                     action == "charge" ? -current_a : current_a,
                     csv, default_voltage_ceiling_for_pack(pack), 40.0);
        remaining -= dt;

        if (stop_on_empty && action == "discharge" && pack.depleted()) {
            if (!csv) std::cout << "Pack depleted; stopping discharge early.\n";
            break;
        }
    }
}

static double optimize_charge_current(const SimPack& pack, double duration_s, double step_s,
                                      double current_limit_a, double target_temp_c,
                                      double voltage_ceiling_v) {
    const double max_current = std::max(0.1, current_limit_a);
    opt::HillClimbing::Config config;
    config.dimensions = 1;
    config.max_iterations = 30;
    config.neighbours_per_iteration = 18;
    config.max_restarts = 3;
    config.step_sigma = std::max(0.1, max_current / 8.0);
    config.lower_bound = 0.0;
    config.upper_bound = max_current;
    config.seed = static_cast<unsigned int>(pack.elapsed_s + duration_s + step_s + pack.cells.size());

    auto optimizer = opt::create_optimizer(config);
    const double baseline_soc = pack.average_soc();
    const auto objective = [&](const std::vector<double>& state) {
        const double current = std::max(0.0, state[0]);
        SimPack trial = pack;
        const double current_per_cell = current / static_cast<double>(trial.config.parallel);
        double absorbed_wh = 0.0;
        for (auto& sim_cell : trial.cells) {
            absorbed_wh += sim_cell.cell.charge(current_per_cell, duration_s);
        }
        apply_thermal_and_health(trial, -current, duration_s);

        const double terminal_voltage = trial.terminal_voltage(-current);
        const double voltage_penalty =
            std::max(0.0, terminal_voltage - voltage_ceiling_v);
        const double temperature_penalty =
            std::max(0.0, trial.max_temperature_c() - target_temp_c);
        const double soc_gain = std::max(0.0, trial.average_soc() - baseline_soc);

        return -(absorbed_wh + soc_gain * 100.0)
            + voltage_penalty * 1000.0
            + temperature_penalty * 25.0
            + current * 0.01;
    };

    const double initial_guess =
        std::min(max_current, std::max(0.25, pack.capacity_ah()));
    const auto best_solution = optimizer->optimize(objective, {initial_guess});
    if (best_solution.empty()) return initial_guess;
    return clamp(best_solution.front(), 0.0, max_current);
}

static void advance_optimization_charge(SimPack& pack, double duration_s, double step_s,
                                        double current_limit_a, double target_temp_c,
                                        double voltage_ceiling_v, bool csv) {
    if (duration_s < 0.0) throw std::runtime_error("duration_s must be non-negative");
    if (step_s <= 0.0) throw std::runtime_error("step_s must be positive");

    double remaining = duration_s;
    while (remaining > 1e-9) {
        const double dt = std::min(step_s, remaining);
        const double tapered_limit =
            taper_charge_limit(pack, current_limit_a, target_temp_c, voltage_ceiling_v);
        const double optimized_current =
            optimize_charge_current(pack, dt, step_s, tapered_limit,
                                    target_temp_c, voltage_ceiling_v);
        const double current_per_cell =
            optimized_current / static_cast<double>(pack.config.parallel);

        for (auto& sim_cell : pack.cells) {
            pack.absorbed_wh += sim_cell.cell.charge(current_per_cell, dt);
        }
        pack.throughput_ah += optimized_current * dt / 3600.0;

        apply_thermal_and_health(pack, -optimized_current, dt);
        if (pack.particle_simulator) pack.particle_simulator->advance(pack.average_soc());
        pack.elapsed_s += dt;
        print_status(std::cout, pack, "opt_charge", -optimized_current,
                     csv, voltage_ceiling_v, target_temp_c);
        if (!csv) {
            const auto condition =
                evaluate_conditions(pack, -optimized_current,
                                    voltage_ceiling_v, target_temp_c);
            std::cout << "         taper: limit=" << std::fixed << std::setprecision(2)
                      << current_limit_a << "A -> " << tapered_limit << "A\n";
            std::cout << "         monitor: " << condition.status << " - " << condition.note
                      << " (target_temp=" << std::fixed << std::setprecision(1) << target_temp_c
                      << "C, voltage_ceiling=" << voltage_ceiling_v << "V)\n";
        }
        remaining -= dt;
    }
}

void execute_script(const std::vector<ScriptLine>& lines, SimPack& pack, bool csv) {
    print_header(std::cout, pack, csv);
    print_status(std::cout, pack, "initial", 0.0, csv,
                 default_voltage_ceiling_for_pack(pack), 40.0);

    for (const auto& line : lines) {
        if (line.command == "pack" || line.command == "mixture" || line.command == "particles" ||
            line.command == "output") continue;

        std::string action = line.command;
        const std::string mode = normalize_key(arg_string(line, "mode"));
        if (action == "run") action = mode.empty() ? "discharge" : mode;
        if (action == "load") action = "discharge";
        if (action == "charge" && mode == "optimization") action = "optimization";

        if (action != "discharge" && action != "charge" &&
            action != "rest" && action != "optimization") {
            throw std::runtime_error(
                "Line " + std::to_string(line.line_number) +
                ": unknown command '" + line.command + "'");
        }

        const double duration_s = arg_double(
            line, "duration_s",
            arg_double(line, "seconds", arg_double(line, "duration", 0.0)));
        const double step_s = arg_double(
            line, "step_s",
            arg_double(line, "interval_s", std::min(60.0, duration_s)));
        const double current_a = action == "rest"
            ? 0.0
            : arg_double(line, "current_a", arg_double(line, "amps", 0.0));

        if ((action == "charge" || action == "discharge") && current_a <= 0.0) {
            throw std::runtime_error(
                "Line " + std::to_string(line.line_number) +
                ": current_a must be positive for " + action);
        }

        if (action == "optimization") {
            const double target_temp_c = arg_double(line, "target_temp_c", 42.0);
            const double current_limit_a =
                current_a > 0.0 ? current_a : std::max(0.5, pack.capacity_ah() * 1.5);
            const double voltage_ceiling_v = arg_double(
                line, "voltage_ceiling_v",
                arg_double(line, "voltage_limit_v", default_charge_voltage_limit(pack)));
            advance_optimization_charge(pack, duration_s, step_s, current_limit_a,
                                        target_temp_c, voltage_ceiling_v, csv);
        } else {
            advance_pack(pack, action, current_a, duration_s, step_s, true, csv);
        }
    }
}

} // namespace battery_simulator
