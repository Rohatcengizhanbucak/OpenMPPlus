#pragma once

#include <cstdint>
#include <span>
#include <string_view>
#include <vector>

namespace omp_plus
{
struct TransportSnapshot
{
    bool available{};
    bool connected{};
    std::uint64_t generation{};
    std::string_view profile;
};

class IClientTransport
{
  public:
    virtual ~IClientTransport() = default;

    [[nodiscard]] virtual TransportSnapshot refresh() = 0;
    [[nodiscard]] virtual bool send(std::span<const std::uint8_t> frame) = 0;
    [[nodiscard]] virtual bool receive(std::vector<std::uint8_t>& frame) = 0;
    virtual void stop() noexcept = 0;
};
} // namespace omp_plus
