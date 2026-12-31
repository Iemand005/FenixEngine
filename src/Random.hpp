#pragma once

#include <random>

namespace fe {

// Shared random engine for the whole engine. Each thread gets its own
// instance so calls stay safe without locking.
inline std::mt19937& RandomEngine() {
    thread_local std::mt19937 rng(std::random_device{}());
    return rng;
}

// Return a float in [0, 1).
inline float RandomFloat() {
    std::uniform_real_distribution<float> dist(0.0f, 1.0f);
    return dist(RandomEngine());
}

// Return a float in [min, max].
inline float RandomFloat(float min, float max) {
    std::uniform_real_distribution<float> dist(min, max);
    return dist(RandomEngine());
}

// Return a double in [0, 1).
inline double RandomDouble() {
    std::uniform_real_distribution<double> dist(0.0, 1.0);
    return dist(RandomEngine());
}

// Return a double in [min, max].
inline double RandomDouble(double min, double max) {
    std::uniform_real_distribution<double> dist(min, max);
    return dist(RandomEngine());
}

// Return an int in [min, max].
inline int RandomInt(int min, int max) {
    std::uniform_int_distribution<int> dist(min, max);
    return dist(RandomEngine());
}

// Return an unsigned int in [min, max].
inline unsigned int RandomUInt(unsigned int min, unsigned int max) {
    std::uniform_int_distribution<unsigned int> dist(min, max);
    return dist(RandomEngine());
}

// Convenience class so callers can write fe::Random::Next...()
struct Random {
    static float Next() { return RandomFloat(); }
    static float Next(float min, float max) { return RandomFloat(min, max); }
    static float NextFloat() { return RandomFloat(); }
    static float NextFloat(float min, float max) { return RandomFloat(min, max); }
    static double NextDouble() { return RandomDouble(); }
    static double NextDouble(double min, double max) { return RandomDouble(min, max); }
    static int NextInt(int min, int max) { return RandomInt(min, max); }
    static unsigned int NextUInt(unsigned int min, unsigned int max) { return RandomUInt(min, max); }

    // Aliases for other common naming styles.
    static float Get() { return RandomFloat(); }
    static float Get(float min, float max) { return RandomFloat(min, max); }
    static float Value() { return RandomFloat(); }
    static float Value(float min, float max) { return RandomFloat(min, max); }
};

} // namespace fe