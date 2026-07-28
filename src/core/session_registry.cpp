#include "openmp_plus/session_registry.hpp"

#include <random>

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

SessionRegistry::SessionRegistry(TokenGenerator tokenGenerator)
    : tokenGenerator_(std::move(tokenGenerator))
{
    if (!tokenGenerator_)
        tokenGenerator_ = randomToken;
}

SessionRegistry::Session SessionRegistry::begin(int peerId, std::uint64_t capabilities,
                                                Clock::time_point now)
{
    std::lock_guard lock(mutex_);
    Session session{.id = nextToken(),
                    .capabilities = capabilities,
                    .lastSequence = 0,
                    .lastOutboundSequence = 0,
                    .lastSeen = now};

    sessions_[peerId] = session;
    return session;
}

SessionRegistry::Validation SessionRegistry::validate(int peerId, std::uint64_t sessionId,
                                                      std::uint32_t sequence, Clock::time_point now)
{
    std::lock_guard lock(mutex_);
    const auto iterator = sessions_.find(peerId);
    if (iterator == sessions_.end())
        return Validation::UnknownPeer;
    if (iterator->second.id != sessionId)
        return Validation::SessionMismatch;
    if (sequence == 0 || sequence <= iterator->second.lastSequence)
        return Validation::Replay;

    iterator->second.lastSequence = sequence;
    iterator->second.lastSeen = now;
    return Validation::Accepted;
}

std::optional<std::uint32_t> SessionRegistry::nextOutboundSequence(int peerId)
{
    std::lock_guard lock(mutex_);
    const auto iterator = sessions_.find(peerId);
    if (iterator == sessions_.end())
        return std::nullopt;

    ++iterator->second.lastOutboundSequence;
    if (iterator->second.lastOutboundSequence == 0)
        iterator->second.lastOutboundSequence = 1;
    return iterator->second.lastOutboundSequence;
}

std::optional<SessionRegistry::Session> SessionRegistry::get(int peerId) const
{
    std::lock_guard lock(mutex_);
    const auto iterator = sessions_.find(peerId);
    if (iterator == sessions_.end())
        return std::nullopt;
    return iterator->second;
}

bool SessionRegistry::isReady(int peerId) const
{
    return get(peerId).has_value();
}

bool SessionRegistry::isReady(int peerId, Clock::duration maximumIdle, Clock::time_point now) const
{
    const std::optional<Session> session = get(peerId);
    return session && now - session->lastSeen <= maximumIdle;
}

void SessionRegistry::end(int peerId)
{
    std::lock_guard lock(mutex_);
    sessions_.erase(peerId);
}

void SessionRegistry::expireOlderThan(Clock::duration maximumIdle, Clock::time_point now)
{
    std::lock_guard lock(mutex_);
    for (auto iterator = sessions_.begin(); iterator != sessions_.end();)
    {
        if (now - iterator->second.lastSeen > maximumIdle)
            iterator = sessions_.erase(iterator);
        else
            ++iterator;
    }
}

void SessionRegistry::clear()
{
    std::lock_guard lock(mutex_);
    sessions_.clear();
}

std::uint64_t SessionRegistry::nextToken()
{
    std::uint64_t token{};
    while (token == 0)
        token = tokenGenerator_();
    return token;
}
} // namespace omp_plus
