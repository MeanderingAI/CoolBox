#ifndef COOLBOX_CHEMISTRY_LITHIUM_PARTICLE_SIMULATOR_HPP
#define COOLBOX_CHEMISTRY_LITHIUM_PARTICLE_SIMULATOR_HPP

#include <cstddef>
#include <cstdint>
#include <random>
#include <string>
#include <vector>

namespace chemistry {

struct ParticleMaterial {
    std::string name;
    double fraction;
    double mobility;
};

struct ParticleSimulationConfig {
    std::size_t site_count = 512;
    double initial_soc = 0.5;
    std::uint32_t seed = 1;
    std::vector<ParticleMaterial> mixture{
        {"graphite", 0.7, 1.0},
        {"silicon", 0.3, 0.35}
    };
};

struct MaterialState {
    std::string name;
    std::size_t site_count = 0;
    std::size_t lithium_ions = 0;
    std::size_t accepted_hops = 0;
};

struct ParticleSimulationState {
    std::size_t step = 0;
    std::size_t lithium_ions = 0;
    double soc = 0.0;
    std::vector<MaterialState> materials;
};

class LithiumParticleSimulator {
public:
    explicit LithiumParticleSimulator(ParticleSimulationConfig config);

    ParticleSimulationState state() const;
    ParticleSimulationState advance();
    ParticleSimulationState advance(double target_soc);

private:
    ParticleSimulationConfig config_;
    std::vector<std::size_t> site_materials_;
    std::vector<bool> occupied_;
    std::mt19937 random_;
    std::size_t step_ = 0;
    std::vector<std::size_t> accepted_hops_by_material_;
};

} // namespace chemistry

#endif
