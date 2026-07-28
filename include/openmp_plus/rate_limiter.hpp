#pragma once

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <unordered_map>

namespace omp_plus
{
class RateLimiter
{
  public:
    using Clock = std::chrono::steady_clock;

    struct Policy
    {
        std::size_t maximumEvents{};
        Clock::duration window{};
    };

    [[nodiscard]] bool allow(std::uint64_t key, Policy policy,
                             Clock::time_point now = Clock::now());
    void erase(std::uint64_t key);
    void clear();

  private:
    struct Bucket
    {
        Clock::time_point windowStarted{};
        std::size_t events{};
    };

    std::unordered_map<std::uint64_t, Bucket> buckets_;
};
} // namespace omp_plus
