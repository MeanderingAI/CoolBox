#include "random_test.hpp"
#include "script_parser.hpp"
#include "simulator.hpp"

#include <cli_tools.hpp>

#include <iostream>
#include <stdexcept>
#include <string>

int main(int argc, const char* const argv[]) {
    os_generics::cli::CommandLineParser parser;
    parser.set_program_name("battery_simulator");
    parser.set_description(
        "Runs a scripted battery pack simulation with temperature, SoH, SoC, and duration output.");
    parser.add_option(
        {"script", 's', true, false, "PATH", "Path to a battery simulation script."});
    parser.add_option(
        {"random-test", 'r', false, false, "",
         "Run with random starting conditions and a built-in test profile."});
    parser.add_option(
        {"csv", '\0', false, false, "", "Emit CSV instead of a fixed-width table."});
    parser.add_option({"help", 'h', false, false, "", "Show help."});
    parser.add_option(
        {"script-help", '\0', false, false, "", "Show the line-oriented script format."});

    auto args = os_generics::cli::argv_to_vector(argc, argv);
    for (auto& arg : args) {
        if (arg == "-rt") arg = "--random-test";
    }

    const auto parsed = parser.parse(args);
    if (parsed.has_option("help")) {
        std::cout << parser.render_help() << "\n\n";
        battery_simulator::print_script_help(std::cout);
        return 0;
    }
    if (parsed.has_option("script-help")) {
        battery_simulator::print_script_help(std::cout);
        return 0;
    }
    if (!parsed.ok()) {
        for (const auto& error : parsed.errors) std::cerr << error << '\n';
        std::cerr << parser.render_help() << '\n';
        return 2;
    }

    if (parsed.has_option("random-test")) {
        try {
            battery_simulator::run_random_test(parsed.has_option("csv"));
        } catch (const std::exception& e) {
            std::cerr << "battery_simulator: " << e.what() << '\n';
            return 1;
        }
        return 0;
    }

    std::string script_path = parsed.option_value("script");
    if (script_path.empty() && !parsed.positionals.empty()) {
        script_path = parsed.positionals.front();
    }
    if (script_path.empty()) {
        std::cerr
            << "No script supplied. Use --script PATH or pass PATH as the first argument.\n\n";
        std::cerr << parser.render_help() << '\n';
        return 2;
    }

    try {
        const auto lines = battery_simulator::load_script(script_path);
        const auto config = battery_simulator::parse_pack_config(lines);
        battery_simulator::SimPack pack = battery_simulator::create_pack(config);
        battery_simulator::execute_script(lines, pack, parsed.has_option("csv"));
    } catch (const std::exception& e) {
        std::cerr << "battery_simulator: " << e.what() << '\n';
        return 1;
    }
    return 0;
}
