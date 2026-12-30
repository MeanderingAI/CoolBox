#pragma once

#include "simulator.hpp"

namespace battery_simulator {

struct RandomTestPlan {
    PackConfig config;
    std::vector<ScriptLine> lines;
};

RandomTestPlan generate_random_test(std::mt19937& rng);
void print_starting_conditions(std::ostream& out, const PackConfig& config);
void run_random_test(bool csv);

} // namespace battery_simulator
