// Milara — générateur aléatoire déterministe (PCG32).
// Même graine => même suite de nombres, sur Mac, Windows et Switch.
#pragma once
#include <cstdint>

namespace mai {

class Rng {
public:
    explicit Rng(uint64_t seed = 0x4d696c617261ull, uint64_t stream = 1) { reseed(seed, stream); }

    void reseed(uint64_t seed, uint64_t stream = 1) {
        state_ = 0;
        inc_ = (stream << 1u) | 1u;
        next();
        state_ += seed;
        next();
    }

    uint32_t next() {
        uint64_t old = state_;
        state_ = old * 6364136223846793005ull + inc_;
        uint32_t xorshifted = uint32_t(((old >> 18u) ^ old) >> 27u);
        uint32_t rot = uint32_t(old >> 59u);
        return (xorshifted >> rot) | (xorshifted << ((32 - rot) & 31));
    }

    // Entier dans [0, n) sans biais.
    uint32_t below(uint32_t n) {
        if (n <= 1) return 0;
        uint32_t threshold = (0u - n) % n;
        for (;;) {
            uint32_t r = next();
            if (r >= threshold) return r % n;
        }
    }
    int range(int lo, int hiInclusive) { return lo + int(below(uint32_t(hiInclusive - lo + 1))); }
    // Réel dans [0, 1).
    float uniform() { return float(next() >> 8) * (1.0f / 16777216.0f); }
    float range(float lo, float hi) { return lo + (hi - lo) * uniform(); }
    bool chance(float p) { return uniform() < p; }
    // Approximation d'une loi normale (somme de 4 tirages), moyenne 0, écart-type ~1.
    float gaussian() {
        float s = uniform() + uniform() + uniform() + uniform();
        return (s - 2.0f) * 1.7320508f;
    }

    uint64_t state() const { return state_; }

private:
    uint64_t state_ = 0, inc_ = 0;
};

// Hachage stable (pour tirer une valeur toujours identique à partir d'un identifiant).
inline uint32_t hash32(uint32_t x) {
    x ^= x >> 16; x *= 0x7feb352dU;
    x ^= x >> 15; x *= 0x846ca68bU;
    x ^= x >> 16;
    return x;
}
inline uint32_t hashCombine(uint32_t a, uint32_t b) { return hash32(a ^ (b + 0x9e3779b9U + (a << 6) + (a >> 2))); }
inline float hashUnit(uint32_t x) { return float(hash32(x) >> 8) * (1.0f / 16777216.0f); }

} // namespace mai
