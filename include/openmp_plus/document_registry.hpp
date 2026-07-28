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
class DocumentRegistry
{
  public:
    using Clock = std::chrono::steady_clock;
    using TokenGenerator = std::function<std::uint64_t()>;

    enum class Validation
    {
        Accepted,
        UnknownPeer,
        NotPublished,
        SessionMismatch,
        DocumentMismatch,
        Expired,
        UnknownAction,
        DisabledAction,
        SlotMismatch,
        DisabledSlot,
        PayloadNotAllowed,
        PayloadTooLarge
    };

    struct ActionResult
    {
        Validation validation{Validation::UnknownPeer};
        protocol::UiDocumentActionRequest request;
        bool documentClosed{};
    };

    explicit DocumentRegistry(TokenGenerator tokenGenerator = {});

    [[nodiscard]] bool begin(int peerId, std::uint32_t documentId, std::string title,
                             std::uint32_t lifetimeMilliseconds,
                             Clock::time_point now = Clock::now());
    [[nodiscard]] bool addSlot(int peerId, std::uint32_t documentId,
                               protocol::UiDocumentSlot slot);
    [[nodiscard]] bool addAction(int peerId, std::uint32_t documentId,
                                 protocol::UiDocumentAction action);
    [[nodiscard]] std::optional<protocol::UiDocumentOpen>
    publish(int peerId, std::uint32_t documentId, Clock::time_point now = Clock::now());
    [[nodiscard]] ActionResult perform(int peerId,
                                       const protocol::UiDocumentActionRequest& request,
                                       Clock::time_point now = Clock::now());
    [[nodiscard]] std::optional<protocol::UiDocumentOpen> get(int peerId) const;
    [[nodiscard]] std::optional<std::uint64_t> clear(int peerId,
                                                     std::uint64_t documentSessionId = 0);
    void clearAll();

  private:
    struct Entry
    {
        protocol::UiDocumentOpen document;
        Clock::time_point expiresAt{};
        bool published{};
    };

    [[nodiscard]] std::uint64_t nextToken();

    mutable std::mutex mutex_;
    std::unordered_map<int, Entry> entries_;
    TokenGenerator tokenGenerator_;
};
} // namespace omp_plus
