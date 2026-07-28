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
class DocumentController
{
  public:
    using Clock = std::chrono::steady_clock;
    using ActionSender =
        std::function<bool(const protocol::UiDocumentActionRequest&, Clock::time_point)>;
    using CloseSender = std::function<bool(std::uint64_t, Clock::time_point)>;

    struct InputState
    {
        bool focused{true};
        bool textInput{};
        bool escape{};
        bool rightMouse{};
    };

    struct Snapshot
    {
        bool active{};
        bool interactive{};
        std::uint64_t documentSessionId{};
        std::uint32_t documentId{};
        std::string title;
        std::vector<protocol::UiDocumentSlot> slots;
        std::vector<protocol::UiDocumentAction> actions;

        friend bool operator==(const Snapshot&, const Snapshot&) = default;
    };

    explicit DocumentController(InputManager& input);

    void setActionSender(ActionSender sender);
    void setCloseSender(CloseSender sender);
    [[nodiscard]] bool applyOpen(protocol::UiDocumentOpen document,
                                 Clock::time_point now = Clock::now());
    void applyClose(std::uint64_t documentSessionId);
    void tick(const InputState& input, Clock::time_point now = Clock::now());
    [[nodiscard]] bool perform(const protocol::UiDocumentActionRequest& request,
                               Clock::time_point now = Clock::now());
    void clear();
    [[nodiscard]] Snapshot snapshot(Clock::time_point now = Clock::now());

  private:
    [[nodiscard]] bool active(Clock::time_point now) const;
    void acquireLease(Clock::time_point now);
    void releaseLease();

    static constexpr std::chrono::milliseconds kLeaseLifetime{650};

    InputManager& input_;
    ActionSender actionSender_;
    CloseSender closeSender_;
    std::optional<protocol::UiDocumentOpen> document_;
    std::optional<InputManager::LeaseId> lease_;
    Clock::time_point expiresAt_{};
};

[[nodiscard]] bool
isUiDocumentActionAllowed(const DocumentController::Snapshot& snapshot,
                          const protocol::UiDocumentActionRequest& request);
} // namespace omp_plus
