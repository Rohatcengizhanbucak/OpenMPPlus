#pragma once

#include "openmp_plus/input_manager.hpp"
#include "openmp_plus/protocol.hpp"

#include <chrono>
#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <vector>

namespace omp_plus
{
class TargetController
{
  public:
    using Clock = std::chrono::steady_clock;
    using ModeSender = std::function<bool(const protocol::TargetMode&, Clock::time_point)>;
    using SelectionSender =
        std::function<bool(const protocol::TargetSelection&, Clock::time_point)>;

    struct InputState
    {
        bool focused{true};
        bool textInput{};
        bool alt{};
        bool escape{};
        bool rightMouse{};
    };

    struct Snapshot
    {
        bool active{};
        bool menuOpen{};
        bool promptVisible{};
        std::uint64_t contextId{};
        std::uint32_t targetId{};
        std::string title;
        std::vector<protocol::TargetOption> options;

        friend bool operator==(const Snapshot&, const Snapshot&) = default;
    };

    explicit TargetController(InputManager& input);

    void setModeSender(ModeSender sender);
    void setSelectionSender(SelectionSender sender);
    [[nodiscard]] bool applyContext(protocol::TargetContext context,
                                    Clock::time_point now = Clock::now());
    void applyClear(std::uint64_t contextId, Clock::time_point now = Clock::now());
    void tick(const InputState& input, Clock::time_point now = Clock::now());
    [[nodiscard]] bool select(std::uint32_t optionId, Clock::time_point now = Clock::now());
    void clear();

    [[nodiscard]] Snapshot snapshot(Clock::time_point now = Clock::now());

  private:
    void openMenu(Clock::time_point now);
    void closeMenu(bool clearContext, Clock::time_point now, bool notifyServer = true);
    [[nodiscard]] const protocol::TargetOption* firstEnabledOption() const;
    [[nodiscard]] const protocol::TargetOption* findEnabledOption(std::uint32_t optionId) const;
    [[nodiscard]] bool active(Clock::time_point now) const;
    void releaseLease();

    static constexpr std::chrono::milliseconds kLeaseLifetime{650};

    InputManager& input_;
    ModeSender modeSender_;
    SelectionSender selectionSender_;
    std::optional<protocol::TargetContext> context_;
    std::optional<InputManager::LeaseId> lease_;
    Clock::time_point expiresAt_{};
    bool menuOpen_{};
    bool lastAlt_{};
};
} // namespace omp_plus
