#include "openmp_plus/input_manager.hpp"

#include <algorithm>
#include <tuple>
#include <utility>

namespace omp_plus
{
std::optional<InputManager::LeaseId> InputManager::acquire(Request request, Clock::time_point now)
{
    if (request.owner.empty() || request.resources == InputResource::None ||
        request.lifetime <= std::chrono::milliseconds::zero())
    {
        return std::nullopt;
    }

    request.lifetime = boundedLifetime(request.lifetime);
    const Clock::time_point expiresAt = now + request.lifetime;
    const LeaseId id = nextId_++;
    leases_.emplace(id, Lease{.id = id, .request = std::move(request), .expiresAt = expiresAt});
    return id;
}

bool InputManager::heartbeat(LeaseId leaseId, std::chrono::milliseconds lifetime,
                             Clock::time_point now)
{
    const auto iterator = leases_.find(leaseId);
    if (iterator == leases_.end() || lifetime <= std::chrono::milliseconds::zero())
        return false;

    iterator->second.request.lifetime = boundedLifetime(lifetime);
    iterator->second.expiresAt = now + iterator->second.request.lifetime;
    return true;
}

bool InputManager::release(LeaseId leaseId)
{
    return leases_.erase(leaseId) != 0;
}

std::size_t InputManager::releaseOwner(const std::string& owner)
{
    std::size_t released{};
    for (auto iterator = leases_.begin(); iterator != leases_.end();)
    {
        if (iterator->second.request.owner == owner)
        {
            iterator = leases_.erase(iterator);
            ++released;
        }
        else
        {
            ++iterator;
        }
    }
    return released;
}

std::size_t InputManager::prune(Clock::time_point now)
{
    std::size_t removed{};
    for (auto iterator = leases_.begin(); iterator != leases_.end();)
    {
        if (now >= iterator->second.expiresAt)
        {
            iterator = leases_.erase(iterator);
            ++removed;
        }
        else
        {
            ++iterator;
        }
    }
    return removed;
}

InputManager::Snapshot InputManager::snapshot(Clock::time_point now)
{
    prune(now);

    Snapshot result;
    if (const Lease* lease = winnerFor(InputResource::Keyboard))
        result.keyboardOwner = lease->request.owner;
    if (const Lease* lease = winnerFor(InputResource::Mouse))
        result.mouseOwner = lease->request.owner;
    if (const Lease* lease = winnerFor(InputResource::GameControls))
    {
        result.gameControlsOwner = lease->request.owner;
        result.blocksGameControls = lease->request.mode == InputMode::Modal;
    }
    return result;
}

std::size_t InputManager::activeLeaseCount() const
{
    return leases_.size();
}

std::chrono::milliseconds InputManager::boundedLifetime(std::chrono::milliseconds requested)
{
    return std::min(requested, kMaximumLifetime);
}

const InputManager::Lease* InputManager::winnerFor(InputResource resource) const
{
    const Lease* winner{};
    for (const auto& [id, lease] : leases_)
    {
        if (!hasResource(lease.request.resources, resource))
            continue;

        if (winner == nullptr || std::tie(lease.request.priority, lease.id) >
                                     std::tie(winner->request.priority, winner->id))
        {
            winner = &lease;
        }
    }
    return winner;
}
} // namespace omp_plus
