#pragma once

#include "openmp_plus/protocol.hpp"

#include <chrono>
#include <cstdint>
#include <functional>
#include <mutex>
#include <optional>
#include <string>
#include <unordered_map>

namespace omp_plus
{
class TargetRegistry
{
  public:
    using Clock = std::chrono::steady_clock;
    using TokenGenerator = std::function<std::uint64_t()>;

    enum class Validation
    {
        Accepted,
        UnknownPeer,
        NotPublished,
        ContextMismatch,
        TargetMismatch,
        Expired,
        UnknownOption,
        DisabledOption
    };

    struct SelectionResult
    {
        Validation validation{Validation::UnknownPeer};
        protocol::TargetSelection selection;
    };

    explicit TargetRegistry(TokenGenerator tokenGenerator = {});

    [[nodiscard]] bool begin(int peerId, std::uint32_t targetId, std::string title,
                             std::uint16_t lifetimeMilliseconds, std::uint16_t flags,
                             Clock::time_point now = Clock::now());
    [[nodiscard]] bool addOption(int peerId, std::uint32_t targetId, protocol::TargetOption option);
    [[nodiscard]] std::optional<protocol::TargetContext>
    publish(int peerId, std::uint32_t targetId, Clock::time_point now = Clock::now());

    [[nodiscard]] Validation validateContext(int peerId, std::uint64_t contextId,
                                             std::uint32_t targetId,
                                             Clock::time_point now = Clock::now()) const;
    [[nodiscard]] SelectionResult select(int peerId, const protocol::TargetSelection& selection,
                                         Clock::time_point now = Clock::now());
    [[nodiscard]] std::optional<protocol::TargetContext> get(int peerId) const;
    [[nodiscard]] std::optional<std::uint64_t> clear(int peerId);
    void clearAll();

  private:
    struct Entry
    {
        protocol::TargetContext context;
        Clock::time_point expiresAt{};
        bool published{};
    };

    [[nodiscard]] std::uint64_t nextToken();

    mutable std::mutex mutex_;
    std::unordered_map<int, Entry> entries_;
    TokenGenerator tokenGenerator_;
};
} // namespace omp_plus
