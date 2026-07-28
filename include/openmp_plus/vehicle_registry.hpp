#pragma once

#include "openmp_plus/protocol.hpp"

#include <optional>
#include <unordered_map>

namespace omp_plus
{
class VehicleRegistry
{
  public:
    [[nodiscard]] bool set(int peerId, protocol::VehicleState state);
    [[nodiscard]] std::optional<protocol::VehicleState> get(int peerId) const;
    [[nodiscard]] std::optional<std::uint32_t> clear(int peerId);
    void clearAll();

  private:
    std::unordered_map<int, protocol::VehicleState> states_;
};
} // namespace omp_plus
