#include "chemistry/lithium_particle_simulator.hpp"

#include <algorithm>
#include <cmath>
#include <numeric>
#include <stdexcept>
#include <utility>

namespace chemistry {

LithiumParticleSimulator::LithiumParticleSimulator(ParticleSimulationConfig config)
    : config_(std::move(config)), random_(config_.seed) {
    if (config_.site_count < 2) {
        throw std::invalid_argument("site count must be at least 2");
    }
    if (!std::isfinite(config_.initial_soc) || config_.initial_soc < 0.0 || config_.initial_soc > 1.0) {
        throw std::invalid_argument("initial SoC must be between 0 and 1");
    }
    if (config_.mixture.empty()) {
        throw std::invalid_argument("mixture must contain at least one material");
    }

    std::vector<double> fractions;
    fractions.reserve(config_.mixture.size());
    double total_fraction = 0.0;
    for (const auto& material : config_.mixture) {
        if (material.name.empty()) {
            throw std::invalid_argument("material names must not be empty");
        }
        if (material.name.find_first_of(",\"\r\n") != std::string::npos) {
            throw std::invalid_argument("material names must not contain CSV delimiters");
        }
        if (!std::isfinite(material.fraction) || material.fraction <= 0.0) {
            throw std::invalid_argument("material fractions must be positive finite values");
        }
        if (!std::isfinite(material.mobility) || material.mobility < 0.0 || material.mobility > 1.0) {
            throw std::invalid_argument("material mobility must be between 0 and 1");
        }
        fractions.push_back(material.fraction);
        total_fraction += material.fraction;
    }
    if (!std::isfinite(total_fraction) || total_fraction <= 0.0) {
        throw std::invalid_argument("mixture fractions must have a positive finite sum");
    }

    site_materials_.resize(config_.site_count);
    occupied_.resize(config_.site_count, false);
    accepted_hops_by_material_.resize(config_.mixture.size(), 0);

    std::discrete_distribution<std::size_t> choose_material(fractions.begin(), fractions.end());
    for (std::size_t site = 0; site < config_.site_count; ++site) {
        site_materials_[site] = choose_material(random_);
    }
    std::vector<std::size_t> sites(config_.site_count);
    std::iota(sites.begin(), sites.end(), 0);
    std::shuffle(sites.begin(), sites.end(), random_);
    const auto initial_lithium_ions = static_cast<std::size_t>(
        std::llround(config_.initial_soc * static_cast<double>(config_.site_count)));
    for (std::size_t i = 0; i < initial_lithium_ions; ++i) {
        occupied_[sites[i]] = true;
    }
}

ParticleSimulationState LithiumParticleSimulator::state() const {
    ParticleSimulationState result;
    result.step = step_;
    result.materials.reserve(config_.mixture.size());
    for (const auto& material : config_.mixture) {
        result.materials.push_back({material.name, 0, 0, 0});
    }
    for (std::size_t site = 0; site < site_materials_.size(); ++site) {
        auto& material_state = result.materials[site_materials_[site]];
        ++material_state.site_count;
        if (occupied_[site]) {
            ++material_state.lithium_ions;
            ++result.lithium_ions;
        }
    }
    for (std::size_t material = 0; material < result.materials.size(); ++material) {
        result.materials[material].accepted_hops = accepted_hops_by_material_[material];
    }
    result.soc = static_cast<double>(result.lithium_ions) / static_cast<double>(config_.site_count);
    return result;
}

ParticleSimulationState LithiumParticleSimulator::advance() {
    std::fill(accepted_hops_by_material_.begin(), accepted_hops_by_material_.end(), 0);
    std::uniform_int_distribution<std::size_t> choose_site(0, config_.site_count - 1);
    std::bernoulli_distribution choose_direction(0.5);

    for (std::size_t attempt = 0; attempt < config_.site_count; ++attempt) {
        const std::size_t source = choose_site(random_);
        if (!occupied_[source]) {
            continue;
        }

        const std::size_t target = choose_direction(random_)
            ? (source + 1) % config_.site_count
            : (source + config_.site_count - 1) % config_.site_count;
        if (occupied_[target]) {
            continue;
        }

        const std::size_t source_material = site_materials_[source];
        const std::size_t target_material = site_materials_[target];
        const double mobility = std::sqrt(
            config_.mixture[source_material].mobility * config_.mixture[target_material].mobility);
        std::bernoulli_distribution accept_hop(mobility);
        if (accept_hop(random_)) {
            occupied_[source] = false;
            occupied_[target] = true;
            ++accepted_hops_by_material_[source_material];
        }
    }

    ++step_;
    return state();
}

ParticleSimulationState LithiumParticleSimulator::advance(double target_soc) {
    if (!std::isfinite(target_soc) || target_soc < 0.0 || target_soc > 1.0) {
        throw std::invalid_argument("target SoC must be between 0 and 1");
    }

    advance();
    const auto target_lithium_ions = static_cast<std::size_t>(
        std::llround(target_soc * static_cast<double>(config_.site_count)));
    const auto current_lithium_ions = state().lithium_ions;
    if (current_lithium_ions != target_lithium_ions) {
        const bool inserting = current_lithium_ions < target_lithium_ions;
        std::vector<std::size_t> candidates;
        for (std::size_t site = 0; site < occupied_.size(); ++site) {
            if (occupied_[site] != inserting) candidates.push_back(site);
        }
        std::shuffle(candidates.begin(), candidates.end(), random_);
        const auto count = inserting
            ? target_lithium_ions - current_lithium_ions
            : current_lithium_ions - target_lithium_ions;
        for (std::size_t i = 0; i < count; ++i) {
            occupied_[candidates[i]] = inserting;
        }
    }
    return state();
}

} // namespace chemistry
