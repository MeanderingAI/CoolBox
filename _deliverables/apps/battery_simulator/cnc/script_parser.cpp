#include "script_parser.hpp"

#include <algorithm>
#include <cmath>
#include <cctype>
#include <fstream>
#include <sstream>
#include <stdexcept>

namespace battery_simulator {

std::string trim(const std::string& text) {
    std::size_t begin = 0;
    while (begin < text.size() && std::isspace(static_cast<unsigned char>(text[begin]))) ++begin;
    std::size_t end = text.size();
    while (end > begin && std::isspace(static_cast<unsigned char>(text[end - 1]))) --end;
    return text.substr(begin, end - begin);
}

std::string lower(std::string text) {
    std::transform(text.begin(), text.end(), text.begin(), [](unsigned char ch) {
        return static_cast<char>(std::tolower(ch));
    });
    return text;
}

std::string normalize_key(std::string key) {
    key = lower(trim(key));
    std::replace(key.begin(), key.end(), '-', '_');
    return key;
}

std::vector<std::string> split_words(const std::string& line) {
    std::istringstream input(line);
    std::vector<std::string> words;
    std::string word;
    while (input >> word) words.push_back(word);
    return words;
}

double parse_double(const std::string& value, const std::string& key) {
    try {
        std::size_t used = 0;
        const double parsed = std::stod(value, &used);
        if (used != value.size()) throw std::invalid_argument("trailing characters");
        return parsed;
    } catch (const std::exception&) {
        throw std::runtime_error("Invalid numeric value for '" + key + "': " + value);
    }
}

int parse_int(const std::string& value, const std::string& key) {
    const double parsed = parse_double(value, key);
    const int rounded = static_cast<int>(std::lround(parsed));
    if (std::fabs(parsed - rounded) > 1e-9) {
        throw std::runtime_error("Expected integer value for '" + key + "': " + value);
    }
    return rounded;
}

double clamp(double value, double lo, double hi) {
    return std::max(lo, std::min(hi, value));
}

double parse_fraction(const std::string& value, const std::string& key) {
    const std::string trimmed_value = trim(value);
    const std::string lowered = lower(trimmed_value);

    if (lowered.size() >= 3 && lowered.substr(lowered.size() - 3) == "ppm") {
        const std::string numeric = trim(trimmed_value.substr(0, trimmed_value.size() - 3));
        double parsed = parse_double(numeric, key);
        return clamp(parsed / 1000000.0, 0.0, 1.0);
    }

    if (!trimmed_value.empty() && trimmed_value.back() == '%') {
        const std::string numeric = trim(trimmed_value.substr(0, trimmed_value.size() - 1));
        double parsed = parse_double(numeric, key);
        return clamp(parsed / 100.0, 0.0, 1.0);
    }

    double parsed = parse_double(trimmed_value, key);
    if (parsed > 1.0) parsed /= 100.0;
    return clamp(parsed, 0.0, 1.0);
}

battery::Chemistry parse_chemistry(const std::string& value) {
    const std::string key = lower(value);
    if (key == "li-ion" || key == "li_ion" || key == "liion" ||
        key == "lithium_ion" || key == "lithium-ion") {
        return battery::Chemistry::LITHIUM_ION;
    }
    if (key == "lipo" || key == "li-po" || key == "li_po" ||
        key == "lithium_polymer" || key == "lithium-polymer") {
        return battery::Chemistry::LITHIUM_POLYMER;
    }
    if (key == "lifepo4" || key == "lfp" || key == "lithium_iron_phosphate") {
        return battery::Chemistry::LITHIUM_IRON_PHOSPHATE;
    }
    if (key == "nimh" || key == "nickel_metal_hydride") {
        return battery::Chemistry::NICKEL_METAL_HYDRIDE;
    }
    if (key == "lead-acid" || key == "lead_acid" || key == "pba") {
        return battery::Chemistry::LEAD_ACID;
    }
    if (key == "alkaline") {
        return battery::Chemistry::ALKALINE;
    }
    throw std::runtime_error("Unknown chemistry: " + value);
}

std::string chemistry_label(battery::Chemistry chemistry) {
    return battery::chemistry_name(chemistry);
}

std::map<std::string, std::string> parse_args(const std::vector<std::string>& words, std::size_t begin) {
    std::map<std::string, std::string> args;
    for (std::size_t i = begin; i < words.size(); ++i) {
        const std::string& word = words[i];
        const std::size_t eq = word.find('=');
        if (eq == std::string::npos || eq == 0) {
            throw std::runtime_error("Expected key=value token, got '" + word + "'");
        }
        args[normalize_key(word.substr(0, eq))] = word.substr(eq + 1);
    }
    return args;
}

static std::vector<chemistry::ParticleMaterial> parse_particle_materials(const std::string& value) {
    std::vector<chemistry::ParticleMaterial> materials;
    std::istringstream input(value);
    std::string component;
    while (std::getline(input, component, ',')) {
        std::istringstream fields(component);
        std::string name;
        std::string fraction;
        std::string mobility;
        std::string extra;
        if (!std::getline(fields, name, ':') ||
            !std::getline(fields, fraction, ':') ||
            !std::getline(fields, mobility, ':') ||
            std::getline(fields, extra, ':') ||
            name.empty() || fraction.empty() || mobility.empty()) {
            throw std::runtime_error(
                "Particle materials must use name:fraction:mobility entries separated by commas");
        }
        name = trim(name);
        materials.push_back({
            name,
            parse_double(trim(fraction), "particle fraction"),
            parse_double(trim(mobility), "particle mobility")
        });
    }
    return materials;
}

bool has_arg(const ScriptLine& line, const std::string& key) {
    return line.args.find(normalize_key(key)) != line.args.end();
}

std::string arg_string(const ScriptLine& line, const std::string& key, const std::string& fallback) {
    const auto it = line.args.find(normalize_key(key));
    return it == line.args.end() ? fallback : it->second;
}

double arg_double(const ScriptLine& line, const std::string& key, double fallback) {
    const auto it = line.args.find(normalize_key(key));
    return it == line.args.end() ? fallback : parse_double(it->second, key);
}

int arg_int(const ScriptLine& line, const std::string& key, int fallback) {
    const auto it = line.args.find(normalize_key(key));
    return it == line.args.end() ? fallback : parse_int(it->second, key);
}

std::vector<ScriptLine> load_script(const std::string& path) {
    std::ifstream file(path);
    if (!file) {
        throw std::runtime_error("Unable to open script: " + path);
    }

    std::vector<ScriptLine> lines;
    std::string raw;
    int line_number = 0;
    while (std::getline(file, raw)) {
        ++line_number;
        const std::size_t comment = raw.find('#');
        if (comment != std::string::npos) raw = raw.substr(0, comment);
        raw = trim(raw);
        if (raw.empty()) continue;

        const auto words = split_words(raw);
        if (words.empty()) continue;

        ScriptLine line;
        line.command = normalize_key(words[0]);
        line.line_number = line_number;
        try {
            line.args = parse_args(words, 1);
        } catch (const std::exception& e) {
            throw std::runtime_error("Line " + std::to_string(line_number) + ": " + e.what());
        }
        lines.push_back(line);
    }

    return lines;
}

PackConfig parse_pack_config(const std::vector<ScriptLine>& lines) {
    PackConfig config;
    bool saw_pack = false;
    bool saw_mixture = false;

    for (const auto& line : lines) {
        if (line.command == "pack") {
            saw_pack = true;
            config.label = arg_string(line, "label", config.label);
            config.series = arg_int(line, "series", config.series);
            config.parallel = arg_int(line, "parallel", config.parallel);
            if (has_arg(line, "cells")) {
                const int cells = arg_int(line, "cells", config.series * config.parallel);
                if (!has_arg(line, "series") && has_arg(line, "parallel")) {
                    if (cells % config.parallel != 0) {
                        throw std::runtime_error("Line " + std::to_string(line.line_number) +
                                                 ": cells must divide evenly by parallel");
                    }
                    config.series = cells / config.parallel;
                } else if (has_arg(line, "series") && !has_arg(line, "parallel")) {
                    if (cells % config.series != 0) {
                        throw std::runtime_error("Line " + std::to_string(line.line_number) +
                                                 ": cells must divide evenly by series");
                    }
                    config.parallel = cells / config.series;
                } else if (!has_arg(line, "series") && !has_arg(line, "parallel")) {
                    config.series = cells;
                    config.parallel = 1;
                }
            }
            if (has_arg(line, "chemistry")) {
                config.chemistry = parse_chemistry(arg_string(line, "chemistry"));
            }
            auto defaults = battery::ChemistryDefaults::for_chemistry(config.chemistry);
            config.capacity_ah = arg_double(line, "capacity_ah", arg_double(line, "capacity", config.capacity_ah));
            if (config.capacity_ah <= 0.0) config.capacity_ah = defaults.typical_capacity;
            config.internal_resistance_ohm = arg_double(
                line, "internal_resistance_ohm",
                arg_double(line, "resistance_ohm", arg_double(line, "r_ohm", config.internal_resistance_ohm)));
            if (config.internal_resistance_ohm <= 0.0) {
                config.internal_resistance_ohm = defaults.typical_internal_resistance;
            }
            config.initial_soc = parse_fraction(arg_string(line, "soc", "100"), "soc");
            config.ambient_c = arg_double(line, "ambient_c", arg_double(line, "temperature_c", config.ambient_c));
            config.initial_soh = parse_fraction(arg_string(line, "soh", "100"), "soh");
        } else if (line.command == "mixture") {
            saw_mixture = true;
            config.mixture.clear();
            for (const auto& item : line.args) {
                config.mixture.push_back({parse_chemistry(item.first), parse_fraction(item.second, item.first)});
            }
        } else if (line.command == "particles") {
            config.particle_simulation_enabled = true;
            const int site_count = arg_int(
                line, "sites", static_cast<int>(config.particle_simulation.site_count));
            if (site_count < 2) {
                throw std::runtime_error("Line " + std::to_string(line.line_number) +
                                         ": particle sites must be >= 2");
            }
            config.particle_simulation.site_count = static_cast<std::size_t>(site_count);
            const int seed = arg_int(line, "seed", static_cast<int>(config.particle_simulation.seed));
            if (seed < 0) {
                throw std::runtime_error("Line " + std::to_string(line.line_number) +
                                         ": particle seed must be non-negative");
            }
            config.particle_simulation.seed = static_cast<std::uint32_t>(seed);
            if (has_arg(line, "materials")) {
                config.particle_simulation.mixture =
                    parse_particle_materials(arg_string(line, "materials"));
            }
        }
    }

    if (!saw_pack) {
        throw std::runtime_error("Script must include a pack line");
    }
    if (config.series < 1 || config.parallel < 1) {
        throw std::runtime_error("Pack series and parallel values must be >= 1");
    }
    if (config.series * config.parallel < 1) {
        throw std::runtime_error("Pack must contain at least one cell");
    }
    if (!saw_mixture || config.mixture.empty()) {
        config.mixture = {{config.chemistry, 1.0}};
    }

    double total_weight = 0.0;
    for (const auto& item : config.mixture) total_weight += item.second;
    if (total_weight <= 0.0) {
        throw std::runtime_error("Mixture weights must sum to more than zero");
    }
    for (auto& item : config.mixture) item.second /= total_weight;

    return config;
}

void print_script_help(std::ostream& out) {
    out << "Script format:\n"
        << "  pack label=demo cells=8 series=4 parallel=2 chemistry=li-ion capacity_ah=3.0 soc=100 soh=100 ambient_c=25\n"
        << "  mixture li-ion=75 lifepo4=25\n"
        << "  mixture li-ion=750000ppm lifepo4=250000ppm\n"
        << "  particles sites=512 seed=1 materials=graphite:70:1.0,silicon:30:0.35\n"
        << "  discharge current_a=12 duration_s=900 step_s=60\n"
        << "  rest duration_s=300 step_s=60\n"
        << "  charge current_a=4 duration_s=600 step_s=60\n"
        << "  charge mode=optimization current_a=6 duration_s=600 step_s=60 target_temp_c=40 voltage_ceiling_v=16.8\n\n"
        << "Commands:\n"
        << "  pack       Defines cell count, series/parallel layout, capacity, chemistry, SoC, SoH, ambient temp.\n"
        << "  mixture    Optional chemistry mix. Values can be fractions, percentages, or ppm.\n"
        << "  particles  Enables the lithium particle model. Materials use name:weight:mobility entries.\n"
        << "             Mobility is a relative hop acceptance factor from 0 to 1; weights are relative.\n"
        << "             Particle occupancy follows pack SoC; this is a coarse lattice model, not an electrochemical prediction.\n"
        << "  discharge  Runs a positive pack current draw.\n"
        << "  charge     Charges the pack.\n"
        << "             Add mode=optimization to reuse the optimizer and search a safe charging current.\n"
        << "             Optional target_temp_c and voltage_ceiling_v tighten online condition monitoring.\n"
        << "  rest       Advances time with thermal cooling and no current.\n"
        << "  run        Generic action: mode=discharge|charge|rest|optimization current_a=... duration_s=...\n";
}

} // namespace battery_simulator
