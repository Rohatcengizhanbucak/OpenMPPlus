#include "openmp_plus/vehicle_registry.hpp"

#include <algorithm>

namespace omp_plus
{
bool VehicleRegistry::set(int peerId, protocol::VehicleState state)
{
    constexpr std::uint16_t allowedFlags =
        static_cast<std::uint16_t>(protocol::VehicleFlag::Engine) |
        static_cast<std::uint16_t>(protocol::VehicleFlag::Locked) |
        static_cast<std::uint16_t>(protocol::VehicleFlag::Lights);
    if (peerId < 0 || state.vehicleId == 0 ||
        state.speedKph > protocol::kMaximumVehicleSpeedKph ||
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
    states_.insert_or_assign(peerId, state);
    return true;
}

std::optional<protocol::VehicleState> VehicleRegistry::get(int peerId) const
{
    const auto iterator = states_.find(peerId);
    return iterator == states_.end() ? std::nullopt
                                     : std::optional<protocol::VehicleState>(iterator->second);
}

std::optional<std::uint32_t> VehicleRegistry::clear(int peerId)
{
    const auto iterator = states_.find(peerId);
    if (iterator == states_.end())
        return std::nullopt;
    const std::uint32_t vehicleId = iterator->second.vehicleId;
    states_.erase(iterator);
    return vehicleId;
}

void VehicleRegistry::clearAll()
{
    states_.clear();
}
} // namespace omp_plus
