#pragma once

#include <cstdint>
#include <span>
#include <string_view>

namespace omp_plus
{
struct SampProfile
{
    std::string_view name;
    std::uint32_t entryPoint{};
    std::uint32_t sampInfoOffset{};
    std::uint32_t rakClientOffset{};
    std::uint32_t chatInputInfoOffset{};
};

[[nodiscard]] std::span<const SampProfile> supportedSampProfiles();
[[nodiscard]] const SampProfile* findSampProfile(std::uint32_t entryPoint);
} // namespace omp_plus
