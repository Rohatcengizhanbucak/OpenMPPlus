#include "openmp_plus/vehicle_controller.hpp"

#include <algorithm>

namespace omp_plus
{
bool VehicleController::apply(protocol::VehicleState state, Clock::time_point now)
{
    constexpr std::uint16_t allowedFlags =
        static_cast<std::uint16_t>(protocol::VehicleFlag::Engine) |
        static_cast<std::uint16_t>(protocol::VehicleFlag::Locked) |
        static_cast<std::uint16_t>(protocol::VehicleFlag::Lights);
    if (state.vehicleId == 0 || state.speedKph > protocol::kMaximumVehicleSpeedKph ||
        state.healthPercent > 100 || state.fuelPercent > 100 ||
        (state.flags & ~allowedFlags) != 0)
    {
        return false;
    }

    if (state.lifetimeMilliseconds == 0)
        state.lifetimeMilliseconds = protocol::kDefaultVehicleStateLifetimeMilliseconds;
    state.lifetimeMilliseconds =
        std::min(state.lifetimeMilliseconds,
                 protocol::kMaximumVehicleStateLifetimeMilliseconds);
    state_ = state;
    expiresAt_ = now + std::chrono::milliseconds(state.lifetimeMilliseconds);
    active_ = true;
    return true;
}

void VehicleController::applyClear(std::uint32_t vehicleId)
{
    if (vehicleId == 0 || (active_ && state_.vehicleId == vehicleId))
        clear();
}

void VehicleController::clear()
{
    state_ = {};
    expiresAt_ = {};
    active_ = false;
}

VehicleController::Snapshot VehicleController::snapshot(Clock::time_point now) const
{
    if (!active_ || now >= expiresAt_)
        return {};

    const auto remaining = std::chrono::duration_cast<std::chrono::milliseconds>(
        expiresAt_ - now);
    return {.active = true,
            .vehicleId = state_.vehicleId,
            .speedKph = state_.speedKph,
            .healthPercent = state_.healthPercent,
            .fuelPercent = state_.fuelPercent,
            .engine = protocol::hasFlag(state_.flags, protocol::VehicleFlag::Engine),
            .locked = protocol::hasFlag(state_.flags, protocol::VehicleFlag::Locked),
            .lights = protocol::hasFlag(state_.flags, protocol::VehicleFlag::Lights),
            .remainingMilliseconds =
                static_cast<std::uint32_t>(std::max<std::int64_t>(remaining.count(), 0))};
}
} // namespace omp_plus
