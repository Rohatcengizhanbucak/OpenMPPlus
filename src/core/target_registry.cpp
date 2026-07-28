#include "openmp_plus/target_registry.hpp"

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

TargetRegistry::TargetRegistry(TokenGenerator tokenGenerator)
    : tokenGenerator_(std::move(tokenGenerator))
{
    if (!tokenGenerator_)
        tokenGenerator_ = randomToken;
}

bool TargetRegistry::begin(int peerId, std::uint32_t targetId, std::string title,
                           std::uint16_t lifetimeMilliseconds, std::uint16_t flags,
                           Clock::time_point now)
{
    if (peerId < 0 || targetId == 0 || title.size() > protocol::kMaximumTargetTitleBytes)
        return false;

    if (lifetimeMilliseconds == 0)
        lifetimeMilliseconds = protocol::kDefaultTargetLifetimeMilliseconds;
    lifetimeMilliseconds =
        std::min(lifetimeMilliseconds, protocol::kMaximumTargetLifetimeMilliseconds);

    std::lock_guard lock(mutex_);
    Entry entry;
    entry.context.contextId = nextToken();
    entry.context.targetId = targetId;
    entry.context.lifetimeMilliseconds = lifetimeMilliseconds;
    entry.context.flags = flags;
    entry.context.title = std::move(title);
    entry.expiresAt = now + std::chrono::milliseconds(lifetimeMilliseconds);
    entries_[peerId] = std::move(entry);
    return true;
}

bool TargetRegistry::addOption(int peerId, std::uint32_t targetId, protocol::TargetOption option)
{
    if (option.id == 0 || option.label.size() > protocol::kMaximumTargetLabelBytes)
        return false;

    std::lock_guard lock(mutex_);
    const auto iterator = entries_.find(peerId);
    if (iterator == entries_.end() || iterator->second.published ||
        iterator->second.context.targetId != targetId ||
        iterator->second.context.options.size() >= protocol::kMaximumTargetOptions)
    {
        return false;
    }

    const auto duplicate = std::find_if(
        iterator->second.context.options.begin(), iterator->second.context.options.end(),
        [&option](const protocol::TargetOption& existing) { return existing.id == option.id; });
    if (duplicate != iterator->second.context.options.end())
        return false;

    iterator->second.context.options.push_back(std::move(option));
    return true;
}

std::optional<protocol::TargetContext> TargetRegistry::publish(int peerId, std::uint32_t targetId,
                                                               Clock::time_point now)
{
    std::lock_guard lock(mutex_);
    const auto iterator = entries_.find(peerId);
    if (iterator == entries_.end() || iterator->second.context.targetId != targetId ||
        iterator->second.context.options.empty())
    {
        return std::nullopt;
    }

    iterator->second.published = true;
    iterator->second.expiresAt =
        now + std::chrono::milliseconds(iterator->second.context.lifetimeMilliseconds);
    return iterator->second.context;
}

TargetRegistry::Validation TargetRegistry::validateContext(int peerId, std::uint64_t contextId,
                                                           std::uint32_t targetId,
                                                           Clock::time_point now) const
{
    std::lock_guard lock(mutex_);
    const auto iterator = entries_.find(peerId);
    if (iterator == entries_.end())
        return Validation::UnknownPeer;
    if (!iterator->second.published)
        return Validation::NotPublished;
    if (iterator->second.context.contextId != contextId)
        return Validation::ContextMismatch;
    if (iterator->second.context.targetId != targetId)
        return Validation::TargetMismatch;
    if (now >= iterator->second.expiresAt)
        return Validation::Expired;
    return Validation::Accepted;
}

TargetRegistry::SelectionResult TargetRegistry::select(int peerId,
                                                       const protocol::TargetSelection& selection,
                                                       Clock::time_point now)
{
    std::lock_guard lock(mutex_);
    SelectionResult result{.selection = selection};
    const auto iterator = entries_.find(peerId);
    if (iterator == entries_.end())
        return result;
    if (!iterator->second.published)
    {
        result.validation = Validation::NotPublished;
        return result;
    }
    if (iterator->second.context.contextId != selection.contextId)
    {
        result.validation = Validation::ContextMismatch;
        return result;
    }
    if (iterator->second.context.targetId != selection.targetId)
    {
        result.validation = Validation::TargetMismatch;
        return result;
    }
    if (now >= iterator->second.expiresAt)
    {
        result.validation = Validation::Expired;
        return result;
    }

    const auto option = std::find_if(iterator->second.context.options.begin(),
                                     iterator->second.context.options.end(),
                                     [&selection](const protocol::TargetOption& candidate)
                                     { return candidate.id == selection.optionId; });
    if (option == iterator->second.context.options.end())
    {
        result.validation = Validation::UnknownOption;
        return result;
    }
    if (!option->enabled)
    {
        result.validation = Validation::DisabledOption;
        return result;
    }

    result.validation = Validation::Accepted;
    entries_.erase(iterator);
    return result;
}

std::optional<protocol::TargetContext> TargetRegistry::get(int peerId) const
{
    std::lock_guard lock(mutex_);
    const auto iterator = entries_.find(peerId);
    if (iterator == entries_.end())
        return std::nullopt;
    return iterator->second.context;
}

std::optional<std::uint64_t> TargetRegistry::clear(int peerId)
{
    std::lock_guard lock(mutex_);
    const auto iterator = entries_.find(peerId);
    if (iterator == entries_.end())
        return std::nullopt;
    const std::uint64_t contextId = iterator->second.context.contextId;
    entries_.erase(iterator);
    return contextId;
}

void TargetRegistry::clearAll()
{
    std::lock_guard lock(mutex_);
    entries_.clear();
}

std::uint64_t TargetRegistry::nextToken()
{
    std::uint64_t token{};
    while (token == 0)
        token = tokenGenerator_();
    return token;
}
} // namespace omp_plus
