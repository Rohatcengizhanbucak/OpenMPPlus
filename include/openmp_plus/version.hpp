#pragma once

#include <cstdint>

namespace omp_plus
{
struct Version
{
    std::uint16_t major{};
    std::uint16_t minor{};
    std::uint16_t patch{};

    friend constexpr bool operator==(const Version&, const Version&) = default;
};

inline constexpr Version kVersion{0, 4, 12};
} // namespace omp_plus
