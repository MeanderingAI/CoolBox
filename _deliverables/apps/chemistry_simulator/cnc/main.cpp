#include "chemistry/lithium_particle_simulator.hpp"

#include <charconv>
#include <cstdint>
#include <iomanip>
#include <iostream>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

namespace {

template <typename Number>
Number parse_number(const std::string& value, const std::string& option) {
    Number parsed{};
    const char* begin = value.data();
    const char* end = begin + value.size();
    const auto result = std::from_chars(begin, end, parsed);
    if (result.ec != std::errc{} || result.ptr != end) {
        throw std::invalid_argument("invalid value for " + option + ": " + value);
    }
    return parsed;
}

std::vector<std::string> split(const std::string& text, char delimiter) {
    std::vector<std::string> parts;
    std::size_t start = 0;
    while (start <= text.size()) {
        const auto end = text.find(delimiter, start);
        parts.push_back(text.substr(start, end == std::string::npos ? end : end - start));
        if (end == std::string::npos) {
            break;
        }
        start = end + 1;
    }
    return parts;
}

std::vector<chemistry::ParticleMaterial> parse_mixture(const std::string& value) {
    std::vector<chemistry::ParticleMaterial> materials;
    for (const auto& component : split(value, ',')) {
        const auto fields = split(component, ':');
        if (fields.size() != 3 || fields[0].empty()) {
            throw std::invalid_argument("mixture components must use name:fraction:mobility");
        }
        materials.push_back({
            fields[0],
            parse_number<double>(fields[1], "--mixture fraction"),
            parse_number<double>(fields[2], "--mixture mobility")
        });
    }
    return materials;
}

void print_help(std::ostream& out) {
    out << "Usage: chemistry_simulator [options]\n"
        << "Run a lattice Monte Carlo model of lithium-ion motion and emit CSV.\n"
        << "Options:\n"
        << "  --sites N             Number of periodic lattice sites (default: 512)\n"
        << "  --steps N             Monte Carlo steps (default: 100)\n"
        << "  --soc FRACTION        Initial lithium occupancy from 0 to 1 (default: 0.5)\n"
        << "  --seed N              Random seed (default: 1)\n"
        << "  --mixture M            Comma-separated name:fraction:mobility components\n"
        << "                        (default: graphite:0.7:1.0,silicon:0.3:0.35)\n"
        << "  --help                Show this help\n"
        << "Fractions are relative weights; mobility is a normalized hop-acceptance factor.\n"
        << "This simplified lattice model is educational and is not an electrochemical prediction.\n";
}

} // namespace

int main(int argc, char* argv[]) {
    chemistry::ParticleSimulationConfig config;
    std::size_t steps = 100;
    for (int i = 1; i < argc; ++i) {
        const std::string option = argv[i];
        if (option == "--help" || option == "-h") {
            print_help(std::cout);
            return 0;
        }
        if (i + 1 >= argc) {
            std::cerr << "Missing value for " << option << '\n';
            return 2;
        }

        const std::string value = argv[++i];
        try {
            if (option == "--sites") {
                config.site_count = parse_number<std::size_t>(value, option);
            } else if (option == "--steps") {
                steps = parse_number<std::size_t>(value, option);
            } else if (option == "--soc") {
                config.initial_soc = parse_number<double>(value, option);
            } else if (option == "--seed") {
                config.seed = parse_number<std::uint32_t>(value, option);
            } else if (option == "--mixture") {
                config.mixture = parse_mixture(value);
            } else {
                throw std::invalid_argument("unknown option: " + option);
            }
        } catch (const std::exception& error) {
            std::cerr << "chemistry_simulator: " << error.what() << '\n';
            return 2;
        }
    }

    try {
        chemistry::LithiumParticleSimulator simulator(std::move(config));
        std::cout << std::setprecision(8);
        std::cout << "step,material,site_count,lithium_ions,concentration,accepted_hops\n";
        const auto write_state = [](const chemistry::ParticleSimulationState& state) {
            for (const auto& material : state.materials) {
                const double concentration = material.site_count == 0
                    ? 0.0
                    : static_cast<double>(material.lithium_ions) / static_cast<double>(material.site_count);
                std::cout << state.step << ',' << material.name << ',' << material.site_count << ','
                          << material.lithium_ions << ',' << concentration << ',' << material.accepted_hops << '\n';
            }
        };
        write_state(simulator.state());
        for (std::size_t step = 0; step < steps; ++step) {
            write_state(simulator.advance());
        }
    } catch (const std::exception& error) {
        std::cerr << "chemistry_simulator: " << error.what() << '\n';
        return 2;
    }
    return 0;
}
