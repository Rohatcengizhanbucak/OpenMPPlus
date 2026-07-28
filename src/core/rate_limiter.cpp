#include "openmp_plus/rate_limiter.hpp"

namespace omp_plus
{
bool RateLimiter::allow(std::uint64_t key, Policy policy, Clock::time_point now)
{
    if (policy.maximumEvents == 0 || policy.window <= Clock::duration::zero())
        return false;

    Bucket& bucket = buckets_[key];
    if (bucket.events == 0 || now - bucket.windowStarted >= policy.window)
    {
        bucket.windowStarted = now;
        bucket.events = 1;
        return true;
    }

    if (bucket.events >= policy.maximumEvents)
        return false;

    ++bucket.events;
    return true;
}

void RateLimiter::erase(std::uint64_t key)
{
    buckets_.erase(key);
}

void RateLimiter::clear()
{
    buckets_.clear();
}
} // namespace omp_plus
