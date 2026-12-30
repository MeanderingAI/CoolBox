#pragma once

#include <battery.h>
#include <chemistry/lithium_particle_simulator.hpp>

#include <map>
#include <ostream>
#include <string>
#include <vector>

namespace battery_simulator {

struct ScriptLine {
    std::string command;
    std::map<std::string, std::string> args;
    int line_number = 0;
};

struct PackConfig {
    std::string label = "pack";
    int series = 1;
    int parallel = 1;
    battery::Chemistry chemistry = battery::Chemistry::LITHIUM_ION;
    double capacity_ah = battery::ChemistryDefaults::for_chemistry(battery::Chemistry::LITHIUM_ION).typical_capacity;
    double internal_resistance_ohm =
        battery::ChemistryDefaults::for_chemistry(battery::Chemistry::LITHIUM_ION).typical_internal_resistance;
    double initial_soc = 1.0;
    double ambient_c = 25.0;
    double initial_soh = 1.0;
    std::vector<std::pair<battery::Chemistry, double>> mixture;
    bool particle_simulation_enabled = false;
    chemistry::ParticleSimulationConfig particle_simulation;
};

std::string trim(const std::string& text);
std::string lower(std::string text);
std::string normalize_key(std::string key);
std::vector<std::string> split_words(const std::string& line);
double parse_double(const std::string& value, const std::string& key);
int parse_int(const std::string& value, const std::string& key);
double parse_fraction(const std::string& value, const std::string& key);
double clamp(double value, double lo, double hi);
battery::Chemistry parse_chemistry(const std::string& value);
std::string chemistry_label(battery::Chemistry chemistry);
std::map<std::string, std::string> parse_args(const std::vector<std::string>& words, std::size_t begin);

bool has_arg(const ScriptLine& line, const std::string& key);
std::string arg_string(const ScriptLine& line, const std::string& key, const std::string& fallback = "");
double arg_double(const ScriptLine& line, const std::string& key, double fallback);
int arg_int(const ScriptLine& line, const std::string& key, int fallback);

std::vector<ScriptLine> load_script(const std::string& path);
PackConfig parse_pack_config(const std::vector<ScriptLine>& lines);
void print_script_help(std::ostream& out);

} // namespace battery_simulator
