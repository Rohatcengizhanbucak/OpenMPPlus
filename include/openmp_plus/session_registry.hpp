#pragma once

#include <chrono>
#include <cstdint>
#include <functional>
#include <mutex>
#include <optional>
#include <unordered_map>

namespace omp_plus
{
class SessionRegistry
{
  public:
    using Clock = std::chrono::steady_clock;
    using TokenGenerator = std::function<std::uint64_t()>;

    struct Session
    {
        std::uint64_t id{};
        std::uint64_t capabilities{};
        std::uint32_t lastSequence{};
        std::uint32_t lastOutboundSequence{};
        Clock::time_point lastSeen{};
    };

    enum class Validation
    {
        Accepted,
        UnknownPeer,
        SessionMismatch,
        Replay
    };

    explicit SessionRegistry(TokenGenerator tokenGenerator = {});

    [[nodiscard]] Session begin(int peerId, std::uint64_t capabilities,
                                Clock::time_point now = Clock::now());

    [[nodiscard]] Validation validate(int peerId, std::uint64_t sessionId, std::uint32_t sequence,
                                      Clock::time_point now = Clock::now());
    [[nodiscard]] std::optional<std::uint32_t> nextOutboundSequence(int peerId);

    [[nodiscard]] std::optional<Session> get(int peerId) const;
    [[nodiscard]] bool isReady(int peerId) const;
    [[nodiscard]] bool isReady(int peerId, Clock::duration maximumIdle,
                               Clock::time_point now = Clock::now()) const;

    void end(int peerId);
    void expireOlderThan(Clock::duration maximumIdle, Clock::time_point now = Clock::now());
    void clear();

  private:
    [[nodiscard]] std::uint64_t nextToken();

    mutable std::mutex mutex_;
    std::unordered_map<int, Session> sessions_;
    TokenGenerator tokenGenerator_;
};
} // namespace omp_plus
