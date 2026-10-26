#pragma once
// Deterministic RNG. The state is saved with the game so outcomes are reproducible:
// same save + same inputs = same result, which makes bug reports actionable.

#include <cmath>
#include <cstdint>

namespace dplc {

class Rng {
public:
    explicit Rng(std::uint64_t seed = 0x9E3779B97F4A7C15ull) : state_(seed) {}

    std::uint64_t next() {
        std::uint64_t z = (state_ += 0x9E3779B97F4A7C15ull);
        z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ull;
        z = (z ^ (z >> 27)) * 0x94D049BB133111EBull;
        return z ^ (z >> 31);
    }

    // Uniform in [0, 1).
    double uniform() { return static_cast<double>(next() >> 11) * 0x1.0p-53; }

    bool chance(double p) {
        if (p <= 0.0) return false;
        if (p >= 1.0) return true;
        return uniform() < p;
    }

    // Probability that a Poisson process with `ratePerHour` fires within `hours`.
    static double hazard(double ratePerHour, double hours) {
        if (ratePerHour <= 0.0 || hours <= 0.0) return 0.0;
        return 1.0 - std::exp(-ratePerHour * hours);
    }

    // Rounds x up or down at random so the expected value equals x.
    std::uint32_t stochasticRound(double x) {
        if (x <= 0.0) return 0;
        const double floorX = std::floor(x);
        const double frac = x - floorX;
        return static_cast<std::uint32_t>(floorX) + (chance(frac) ? 1u : 0u);
    }

    std::uint64_t state() const { return state_; }
    void setState(std::uint64_t s) { state_ = s; }

private:
    std::uint64_t state_;
};

}  // namespace dplc
