#include "test_support.hpp"

#include "openmp_plus/rate_limiter.hpp"

#include <chrono>

void runRateLimiterTests()
{
    using namespace std::chrono_literals;
    using omp_plus::RateLimiter;

    RateLimiter limiter;
    const RateLimiter::Clock::time_point start{};
    const RateLimiter::Policy policy{2, 1s};

    OMP_REQUIRE(limiter.allow(7, policy, start));
    OMP_REQUIRE(limiter.allow(7, policy, start + 100ms));
    OMP_REQUIRE(!limiter.allow(7, policy, start + 200ms));
    OMP_REQUIRE(limiter.allow(8, policy, start + 200ms));
    OMP_REQUIRE(limiter.allow(7, policy, start + 1s));

    limiter.erase(7);
    OMP_REQUIRE(limiter.allow(7, policy, start + 1100ms));
    OMP_REQUIRE(!limiter.allow(9, {0, 1s}, start));
    OMP_REQUIRE(!limiter.allow(9, {1, RateLimiter::Clock::duration::zero()}, start));
}
