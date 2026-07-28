#include "openmp_plus/document_registry.hpp"

#include <algorithm>
#include <random>
#include <utility>

namespace omp_plus
{
namespace
{
std::uint64_t randomToken()
{
    static std::random_device device;
    static std::mt19937_64 generator(device());
    static std::mutex generatorMutex;

    std::lock_guard lock(generatorMutex);
    std::uint64_t token{};
    while (token == 0)
        token = generator();
    return token;
}
} // namespace

DocumentRegistry::DocumentRegistry(TokenGenerator tokenGenerator)
    : tokenGenerator_(std::move(tokenGenerator))
{
    if (!tokenGenerator_)
        tokenGenerator_ = randomToken;
}

bool DocumentRegistry::begin(int peerId, std::uint32_t documentId, std::string title,
                             std::uint32_t lifetimeMilliseconds, Clock::time_point now)
{
    if (peerId < 0 || documentId == 0 ||
        title.size() > protocol::kMaximumUiDocumentTitleBytes)
    {
        return false;
    }

    if (lifetimeMilliseconds == 0)
        lifetimeMilliseconds = protocol::kDefaultUiDocumentLifetimeMilliseconds;
    lifetimeMilliseconds =
        std::min(lifetimeMilliseconds, protocol::kMaximumUiDocumentLifetimeMilliseconds);

    std::lock_guard lock(mutex_);
    Entry entry;
    entry.document.documentSessionId = nextToken();
    entry.document.documentId = documentId;
    entry.document.lifetimeMilliseconds = lifetimeMilliseconds;
    entry.document.title = std::move(title);
    entry.expiresAt = now + std::chrono::milliseconds(lifetimeMilliseconds);
    entries_[peerId] = std::move(entry);
    return true;
}

bool DocumentRegistry::addSlot(int peerId, std::uint32_t documentId,
                               protocol::UiDocumentSlot slot)
{
    if (slot.id == 0 || slot.label.size() > protocol::kMaximumUiSlotLabelBytes ||
        slot.value.size() > protocol::kMaximumUiSlotValueBytes)
    {
        return false;
    }

    std::lock_guard lock(mutex_);
    const auto iterator = entries_.find(peerId);
    if (iterator == entries_.end() || iterator->second.published ||
        iterator->second.document.documentId != documentId ||
        iterator->second.document.slots.size() >= protocol::kMaximumUiDocumentSlots)
    {
        return false;
    }

    const auto duplicate = std::find_if(
        iterator->second.document.slots.begin(), iterator->second.document.slots.end(),
        [&slot](const protocol::UiDocumentSlot& existing) { return existing.id == slot.id; });
    if (duplicate != iterator->second.document.slots.end())
        return false;

    iterator->second.document.slots.push_back(std::move(slot));
    return true;
}

bool DocumentRegistry::addAction(int peerId, std::uint32_t documentId,
                                 protocol::UiDocumentAction action)
{
    constexpr std::uint16_t allowedFlags =
        static_cast<std::uint16_t>(protocol::UiActionFlag::CloseOnSuccess) |
        static_cast<std::uint16_t>(protocol::UiActionFlag::AllowPayload);
    if (action.id == 0 || action.label.size() > protocol::kMaximumUiActionLabelBytes ||
        (action.flags & ~allowedFlags) != 0)
    {
        return false;
    }

    std::lock_guard lock(mutex_);
    const auto iterator = entries_.find(peerId);
    if (iterator == entries_.end() || iterator->second.published ||
        iterator->second.document.documentId != documentId ||
        iterator->second.document.actions.size() >= protocol::kMaximumUiDocumentActions)
    {
        return false;
    }

    if (action.slotId != 0)
    {
        const auto slot = std::find_if(
            iterator->second.document.slots.begin(), iterator->second.document.slots.end(),
            [&action](const protocol::UiDocumentSlot& candidate)
            { return candidate.id == action.slotId; });
        if (slot == iterator->second.document.slots.end())
            return false;
    }

    const auto duplicate = std::find_if(
        iterator->second.document.actions.begin(), iterator->second.document.actions.end(),
        [&action](const protocol::UiDocumentAction& existing)
        { return existing.id == action.id; });
    if (duplicate != iterator->second.document.actions.end())
        return false;

    iterator->second.document.actions.push_back(std::move(action));
    return true;
}

std::optional<protocol::UiDocumentOpen>
DocumentRegistry::publish(int peerId, std::uint32_t documentId, Clock::time_point now)
{
    std::lock_guard lock(mutex_);
    const auto iterator = entries_.find(peerId);
    if (iterator == entries_.end() || iterator->second.document.documentId != documentId ||
        iterator->second.document.actions.empty())
    {
        return std::nullopt;
    }

    iterator->second.published = true;
    iterator->second.expiresAt =
        now + std::chrono::milliseconds(iterator->second.document.lifetimeMilliseconds);
    return iterator->second.document;
}

DocumentRegistry::ActionResult
DocumentRegistry::perform(int peerId, const protocol::UiDocumentActionRequest& request,
                          Clock::time_point now)
{
    std::lock_guard lock(mutex_);
    ActionResult result{.request = request};
    const auto iterator = entries_.find(peerId);
    if (iterator == entries_.end())
        return result;
    if (!iterator->second.published)
    {
        result.validation = Validation::NotPublished;
        return result;
    }
    if (iterator->second.document.documentSessionId != request.documentSessionId)
    {
        result.validation = Validation::SessionMismatch;
        return result;
    }
    if (iterator->second.document.documentId != request.documentId)
    {
        result.validation = Validation::DocumentMismatch;
        return result;
    }
    if (now >= iterator->second.expiresAt)
    {
        result.validation = Validation::Expired;
        entries_.erase(iterator);
        return result;
    }
    if (request.payload.size() > protocol::kMaximumUiActionPayloadBytes)
    {
        result.validation = Validation::PayloadTooLarge;
        return result;
    }

    const auto action = std::find_if(
        iterator->second.document.actions.begin(), iterator->second.document.actions.end(),
        [&request](const protocol::UiDocumentAction& candidate)
        { return candidate.id == request.actionId; });
    if (action == iterator->second.document.actions.end())
    {
        result.validation = Validation::UnknownAction;
        return result;
    }
    if (!action->enabled)
    {
        result.validation = Validation::DisabledAction;
        return result;
    }
    if (action->slotId != request.slotId)
    {
        result.validation = Validation::SlotMismatch;
        return result;
    }
    if (request.slotId != 0)
    {
        const auto slot = std::find_if(
            iterator->second.document.slots.begin(), iterator->second.document.slots.end(),
            [&request](const protocol::UiDocumentSlot& candidate)
            { return candidate.id == request.slotId; });
        if (slot == iterator->second.document.slots.end())
        {
            result.validation = Validation::SlotMismatch;
            return result;
        }
        if (!slot->enabled)
        {
            result.validation = Validation::DisabledSlot;
            return result;
        }
    }
    if (!request.payload.empty() &&
        !protocol::hasFlag(action->flags, protocol::UiActionFlag::AllowPayload))
    {
        result.validation = Validation::PayloadNotAllowed;
        return result;
    }

    result.validation = Validation::Accepted;
    if (protocol::hasFlag(action->flags, protocol::UiActionFlag::CloseOnSuccess))
    {
        result.documentClosed = true;
        entries_.erase(iterator);
    }
    return result;
}

std::optional<protocol::UiDocumentOpen> DocumentRegistry::get(int peerId) const
{
    std::lock_guard lock(mutex_);
    const auto iterator = entries_.find(peerId);
    if (iterator == entries_.end())
        return std::nullopt;
    return iterator->second.document;
}

std::optional<std::uint64_t> DocumentRegistry::clear(int peerId,
                                                     std::uint64_t documentSessionId)
{
    std::lock_guard lock(mutex_);
    const auto iterator = entries_.find(peerId);
    if (iterator == entries_.end() ||
        (documentSessionId != 0 &&
         iterator->second.document.documentSessionId != documentSessionId))
    {
        return std::nullopt;
    }
    const std::uint64_t clearedSessionId = iterator->second.document.documentSessionId;
    entries_.erase(iterator);
    return clearedSessionId;
}

void DocumentRegistry::clearAll()
{
    std::lock_guard lock(mutex_);
    entries_.clear();
}

std::uint64_t DocumentRegistry::nextToken()
{
    std::uint64_t token{};
    while (token == 0)
        token = tokenGenerator_();
    return token;
}
} // namespace omp_plus
