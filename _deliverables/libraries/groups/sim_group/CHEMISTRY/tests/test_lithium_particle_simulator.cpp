#include "chemistry/lithium_particle_simulator.hpp"

#include <stdexcept>

int main() {
    chemistry::ParticleSimulationConfig config;
    config.site_count = 64;
    config.initial_soc = 0.5;
    config.seed = 7;
    config.mixture = {
        {"graphite", 0.7, 1.0},
        {"silicon", 0.3, 0.35}
    };

    chemistry::LithiumParticleSimulator first(config);
    chemistry::LithiumParticleSimulator second(config);
    auto first_state = first.state();
    auto second_state = second.state();
    if (first_state.lithium_ions != second_state.lithium_ions ||
        first_state.lithium_ions != 32 ||
        first_state.materials.size() != second_state.materials.size()) {
        return 1;
    }
    const auto initial_lithium_ions = first_state.lithium_ions;
    bool observed_hop = false;

    for (std::size_t step = 0; step < 20; ++step) {
        first_state = first.advance();
        second_state = second.advance();
        if (first_state.lithium_ions != second_state.lithium_ions ||
            first_state.lithium_ions != initial_lithium_ions ||
            first_state.materials.size() != second_state.materials.size()) {
            return 1;
        }
        std::size_t site_count = 0;
        std::size_t lithium_ions = 0;
        for (std::size_t material = 0; material < first_state.materials.size(); ++material) {
            if (first_state.materials[material].site_count != second_state.materials[material].site_count ||
                first_state.materials[material].lithium_ions != second_state.materials[material].lithium_ions ||
                first_state.materials[material].accepted_hops != second_state.materials[material].accepted_hops) {
                return 1;
            }
            site_count += first_state.materials[material].site_count;
            lithium_ions += first_state.materials[material].lithium_ions;
            observed_hop = observed_hop || first_state.materials[material].accepted_hops > 0;
        }
        if (site_count != config.site_count || lithium_ions != first_state.lithium_ions) {
            return 1;
        }
    }
    if (!observed_hop) {
        return 1;
    }

    first_state = first.advance(0.75);
    if (first_state.lithium_ions != 48 || first_state.soc != 0.75) {
        return 1;
    }
    first_state = first.advance(0.25);
    if (first_state.lithium_ions != 16 || first_state.soc != 0.25) {
        return 1;
    }

    config.site_count = 1;
    try {
        chemistry::LithiumParticleSimulator invalid(config);
    } catch (const std::invalid_argument&) {
        return 0;
    }
    return 1;
}
