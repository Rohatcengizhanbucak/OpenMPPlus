#pragma once

#include "openmp_plus/protocol.hpp"

#include <chrono>
#include <cstdint>

namespace omp_plus
{
class VehicleController
{
  public:
    using Clock = std::chrono::steady_clock;

    struct Snapshot
    {
        bool active{};
        std::uint32_t vehicleId{};
        std::uint16_t speedKph{};
        std::uint32_t healthPercent{};
        std::uint32_t fuelPercent{};
        bool engine{};
        bool locked{};
        bool lights{};
        std::uint32_t remainingMilliseconds{};

        friend bool operator==(const Snapshot&, const Snapshot&) = default;
    };

    [[nodiscard]] bool apply(protocol::VehicleState state,
                             Clock::time_point now = Clock::now());
    void applyClear(std::uint32_t vehicleId);
    void clear();
    [[nodiscard]] Snapshot snapshot(Clock::time_point now = Clock::now()) const;

  private:
    protocol::VehicleState state_;
    Clock::time_point expiresAt_{};
    bool active_{};
};
} // namespace omp_plus
