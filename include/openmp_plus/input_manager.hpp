#pragma once

#include <chrono>
#include <cstdint>
#include <optional>
#include <string>
#include <unordered_map>

namespace omp_plus
{
enum class InputMode
{
    Passive,
    Modal
};

enum class InputResource : std::uint32_t
{
    None = 0,
    Keyboard = 1U << 0,
    Mouse = 1U << 1,
    GameControls = 1U << 2
};

constexpr InputResource operator|(InputResource left, InputResource right)
{
    return static_cast<InputResource>(static_cast<std::uint32_t>(left) |
                                      static_cast<std::uint32_t>(right));
}

constexpr bool hasResource(InputResource resources, InputResource resource)
{
    return (static_cast<std::uint32_t>(resources) & static_cast<std::uint32_t>(resource)) != 0;
}

class InputManager
{
  public:
    using Clock = std::chrono::steady_clock;
    using LeaseId = std::uint64_t;

    struct Request
    {
        std::string owner;
        InputMode mode{InputMode::Passive};
        InputResource resources{InputResource::None};
        int priority{};
        std::chrono::milliseconds lifetime{650};
    };

    struct Snapshot
    {
        std::optional<std::string> keyboardOwner;
        std::optional<std::string> mouseOwner;
        std::optional<std::string> gameControlsOwner;
        bool blocksGameControls{};
    };

    [[nodiscard]] std::optional<LeaseId> acquire(Request request,
                                                 Clock::time_point now = Clock::now());

    [[nodiscard]] bool heartbeat(LeaseId leaseId, std::chrono::milliseconds lifetime,
                                 Clock::time_point now = Clock::now());

    [[nodiscard]] bool release(LeaseId leaseId);
    std::size_t releaseOwner(const std::string& owner);
    std::size_t prune(Clock::time_point now = Clock::now());

    [[nodiscard]] Snapshot snapshot(Clock::time_point now = Clock::now());
    [[nodiscard]] std::size_t activeLeaseCount() const;

  private:
    struct Lease
    {
        LeaseId id{};
        Request request;
        Clock::time_point expiresAt{};
    };

    static constexpr std::chrono::milliseconds kMaximumLifetime{5000};

    [[nodiscard]] static std::chrono::milliseconds
    boundedLifetime(std::chrono::milliseconds requested);

    [[nodiscard]] const Lease* winnerFor(InputResource resource) const;

    LeaseId nextId_{1};
    std::unordered_map<LeaseId, Lease> leases_;
};
} // namespace omp_plus
