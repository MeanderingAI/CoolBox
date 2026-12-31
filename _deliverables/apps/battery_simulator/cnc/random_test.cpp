#include "random_test.hpp"

#include <iomanip>
#include <iostream>
#include <map>

namespace battery_simulator {

namespace {

double rand_uniform(std::mt19937& rng, double lo, double hi) {
    std::uniform_real_distribution<double> dist(lo, hi);
    return dist(rng);
}

int rand_int(std::mt19937& rng, int lo, int hi) {
    std::uniform_int_distribution<int> dist(lo, hi);
    return dist(rng);
}

battery::Chemistry rand_chemistry(std::mt19937& rng) {
    static const battery::Chemistry choices[] = {
        battery::Chemistry::LITHIUM_ION,
        battery::Chemistry::LITHIUM_POLYMER,
        battery::Chemistry::LITHIUM_IRON_PHOSPHATE,
        battery::Chemistry::NICKEL_METAL_HYDRIDE,
    };
    return choices[rand_int(rng, 0,
        static_cast<int>(sizeof(choices) / sizeof(choices[0])) - 1)];
}

ScriptLine make_script_line(const std::string& command, int line_number,
                            const std::map<std::string, std::string>& args) {
    ScriptLine line;
    line.command = normalize_key(command);
    line.line_number = line_number;
    line.args = args;
    return line;
}

} // namespace

void print_starting_conditions(std::ostream& out, const PackConfig& config) {
    out << "Random test starting conditions\n";
    out << std::fixed << std::setprecision(2);
    out << "  label: " << config.label << '\n';
    out << "  layout: " << config.series << "S" << config.parallel << "P"
        << " (" << config.series * config.parallel << " cells)\n";
    out << "  chemistry: " << chemistry_label(config.chemistry) << '\n';
    out << "  capacity_ah: " << config.capacity_ah << '\n';
    out << "  internal_resistance_ohm: " << config.internal_resistance_ohm << '\n';
    out << "  soc: " << config.initial_soc * 100.0 << "%\n";
    out << "  soh: " << config.initial_soh * 100.0 << "%\n";
    out << "  ambient_c: " << config.ambient_c << " C\n";
    out << "  mixture:";
    for (const auto& item : config.mixture) {
        out << ' ' << chemistry_label(item.first) << '=' << item.second * 100.0 << '%';
    }
    out << "\n\n";
}

RandomTestPlan generate_random_test(std::mt19937& rng) {
    RandomTestPlan plan;
    PackConfig& config = plan.config;

    config.label = "random_test";
    config.series = rand_int(rng, 1, 6);
    config.parallel = rand_int(rng, 1, 4);
    config.chemistry = rand_chemistry(rng);

    const auto defaults =
        battery::ChemistryDefaults::for_chemistry(config.chemistry);
    config.capacity_ah = defaults.typical_capacity * rand_uniform(rng, 0.6, 1.8);
    config.internal_resistance_ohm =
        defaults.typical_internal_resistance * rand_uniform(rng, 0.7, 1.5);
    config.initial_soc = rand_uniform(rng, 0.20, 1.0);
    config.initial_soh = rand_uniform(rng, 0.75, 1.0);
    config.ambient_c = rand_uniform(rng, -5.0, 40.0);

    if (rand_uniform(rng, 0.0, 1.0) < 0.7 ||
        config.chemistry == battery::Chemistry::NICKEL_METAL_HYDRIDE) {
        config.mixture = {{config.chemistry, 1.0}};
    } else {
        battery::Chemistry secondary = rand_chemistry(rng);
        while (secondary == config.chemistry) secondary = rand_chemistry(rng);
        const double primary_weight = rand_uniform(rng, 0.55, 0.85);
        config.mixture = {
            {config.chemistry, primary_weight},
            {secondary, 1.0 - primary_weight},
        };
    }

    const double pack_capacity_ah =
        config.capacity_ah * static_cast<double>(config.parallel);
    const double discharge_current_a =
        pack_capacity_ah * rand_uniform(rng, 0.5, 1.5);
    const double charge_current_a =
        pack_capacity_ah * rand_uniform(rng, 0.25, 0.6);
    const double discharge_duration_s = rand_uniform(rng, 180.0, 480.0);
    const double rest_duration_s = rand_uniform(rng, 60.0, 180.0);
    const double charge_duration_s = rand_uniform(rng, 120.0, 360.0);

    plan.lines = {
        make_script_line("discharge", 1,
            {{"current_a", std::to_string(discharge_current_a)},
             {"duration_s", std::to_string(discharge_duration_s)},
             {"step_s", "60"}}),
        make_script_line("rest", 2,
            {{"duration_s", std::to_string(rest_duration_s)},
             {"step_s", "60"}}),
        make_script_line("charge", 3,
            {{"current_a", std::to_string(charge_current_a)},
             {"duration_s", std::to_string(charge_duration_s)},
             {"step_s", "60"}}),
    };
    return plan;
}

void run_random_test(bool csv) {
    std::random_device seed_source;
    std::mt19937 rng(seed_source());
    const RandomTestPlan plan = generate_random_test(rng);
    print_starting_conditions(std::cout, plan.config);

    SimPack pack = create_pack(plan.config);
    execute_script(plan.lines, pack, csv);
}

} // namespace battery_simulator
