#pragma once

#include <cstdint>
#include <random>

namespace atomsphere
{
class Random
{
public:
    explicit Random(std::uint32_t seed) : engine(seed) {}

    std::uint32_t next(std::uint32_t bound)
    {
        // Rejection sampling keeps the mapping stable across C++ library implementations.
        const auto threshold = static_cast<std::uint32_t>(0u - bound) % bound;
        std::uint32_t draw;
        do { draw = static_cast<std::uint32_t>(engine()); } while (draw < threshold);
        return draw % bound;
    }

private:
    std::mt19937 engine;
};
}
