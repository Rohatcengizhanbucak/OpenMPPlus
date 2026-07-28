#include "test_support.hpp"

#include "openmp_plus/samp_profile.hpp"

void runSampProfileTests()
{
    using namespace omp_plus;

    OMP_REQUIRE(supportedSampProfiles().size() == 4);
    OMP_REQUIRE(findSampProfile(0x31DF13) != nullptr);
    OMP_REQUIRE(findSampProfile(0x0CC4D0) != nullptr);
    OMP_REQUIRE(findSampProfile(0x0CBCB0) != nullptr);

    const SampProfile* installedProfile = findSampProfile(0x0FDB60);
    OMP_REQUIRE(installedProfile != nullptr);
    OMP_REQUIRE(installedProfile->name == "SA-MP 0.3.DL-R1");
    OMP_REQUIRE(installedProfile->sampInfoOffset == 0x2ACA24);
    OMP_REQUIRE(installedProfile->rakClientOffset == 0x2C);
    OMP_REQUIRE(installedProfile->chatInputInfoOffset == 0x2ACA14);
    OMP_REQUIRE(findSampProfile(0x123456) == nullptr);
}
