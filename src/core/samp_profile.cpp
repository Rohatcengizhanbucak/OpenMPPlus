#include "openmp_plus/samp_profile.hpp"

#include <array>

namespace omp_plus
{
namespace
{
constexpr std::array kProfiles{
    SampProfile{"SA-MP 0.3.7-R1", 0x31DF13, 0x21A0F8, 0x3C9, 0x21A0E8},
    SampProfile{"SA-MP 0.3.7-R3-1", 0x0CC4D0, 0x26E8DC, 0x2C, 0x26E8CC},
    SampProfile{"SA-MP 0.3.7-R4", 0x0CBCB0, 0x26EA0C, 0x2C, 0x26E9FC},
    SampProfile{"SA-MP 0.3.DL-R1", 0x0FDB60, 0x2ACA24, 0x2C, 0x2ACA14},
};
} // namespace

std::span<const SampProfile> supportedSampProfiles()
{
    return kProfiles;
}

const SampProfile* findSampProfile(std::uint32_t entryPoint)
{
    for (const SampProfile& profile : kProfiles)
    {
        if (profile.entryPoint == entryPoint)
            return &profile;
    }
    return nullptr;
}
} // namespace omp_plus
