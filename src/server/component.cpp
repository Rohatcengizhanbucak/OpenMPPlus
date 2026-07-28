#include "component.hpp"

#include "openmp_plus/version.hpp"

#include <algorithm>
#include <chrono>
#include <cstdint>

namespace omp_plus::server
{
namespace
{
using namespace std::chrono_literals;

constexpr auto kMaximumSessionIdle = 15s;

std::uint64_t rateKey(int playerId, protocol::MessageType message)
{
    return static_cast<std::uint64_t>(static_cast<std::uint32_t>(playerId)) << 16U |
           static_cast<std::uint16_t>(message);
}

RateLimiter::Policy ratePolicy(protocol::MessageType message)
{
    switch (message)
    {
    case protocol::MessageType::Hello:
        return {4, 10s};
    case protocol::MessageType::Ping:
        return {12, 10s};
    default:
        return {1, 10s};
    }
}

void clearPlayerRateLimits(RateLimiter& limiter, int playerId)
{
    limiter.erase(rateKey(playerId, protocol::MessageType::Hello));
    limiter.erase(rateKey(playerId, protocol::MessageType::Welcome));
    limiter.erase(rateKey(playerId, protocol::MessageType::Ping));
    limiter.erase(rateKey(playerId, protocol::MessageType::Pong));
    limiter.erase(rateKey(playerId, protocol::MessageType::Error));
}
} // namespace

OpenMPPlusComponent* OpenMPPlusComponent::instance_{};

OpenMPPlusComponent::OpenMPPlusComponent()
{
    instance_ = this;
}

OpenMPPlusComponent::~OpenMPPlusComponent()
{
    if (instance_ == this)
        instance_ = nullptr;
}

OpenMPPlusComponent* OpenMPPlusComponent::instance()
{
    return instance_;
}

StringView OpenMPPlusComponent::componentName() const
{
    return "OpenMP+";
}

SemanticVersion OpenMPPlusComponent::componentVersion() const
{
    return SemanticVersion(static_cast<std::uint8_t>(kVersion.major),
                           static_cast<std::uint8_t>(kVersion.minor),
                           static_cast<std::uint8_t>(kVersion.patch), 0);
}

void OpenMPPlusComponent::onLoad(ICore* core)
{
    core_ = core;
    core_->getPlayers().getPlayerConnectDispatcher().addEventHandler(this);
    core_->addPerRPCInEventHandler<protocol::kRpcId>(this);
    core_->printLn("[OpenMP+] Component loaded on RPC %u.", protocol::kRpcId);
}

void OpenMPPlusComponent::onInit(IComponentList* components)
{
    pawn_ = components->queryComponent<IPawnComponent>();
    if (pawn_)
        pawn_->getEventDispatcher().addEventHandler(this);
}

void OpenMPPlusComponent::onReady()
{
    core_->printLn("[OpenMP+] Foundation is ready.");
}

void OpenMPPlusComponent::onFree(IComponent* component)
{
    if (component == pawn_ && pawn_)
    {
        pawn_->getEventDispatcher().removeEventHandler(this);
        pawn_ = nullptr;
        scripts_.clear();
    }
}

void OpenMPPlusComponent::free()
{
    if (core_)
    {
        core_->removePerRPCInEventHandler<protocol::kRpcId>(this);
        core_->getPlayers().getPlayerConnectDispatcher().removeEventHandler(this);
    }
    if (pawn_)
        pawn_->getEventDispatcher().removeEventHandler(this);
    delete this;
}

void OpenMPPlusComponent::reset()
{
    sessions_.clear();
    rateLimiter_.clear();
}

void OpenMPPlusComponent::onPlayerConnect(IPlayer& player)
{
    sessions_.end(player.getID());
    clearPlayerRateLimits(rateLimiter_, player.getID());
}

void OpenMPPlusComponent::onPlayerDisconnect(IPlayer& player, PeerDisconnectReason)
{
    sessions_.end(player.getID());
    clearPlayerRateLimits(rateLimiter_, player.getID());
}

void OpenMPPlusComponent::onAmxLoad(IPawnScript& script)
{
    script.Register(OpenMPPlusNatives, -1);
    scripts_.push_back(&script);
}

void OpenMPPlusComponent::onAmxUnload(IPawnScript& script)
{
    scripts_.erase(std::remove(scripts_.begin(), scripts_.end(), &script), scripts_.end());
}

bool OpenMPPlusComponent::onReceive(IPlayer& player, NetworkBitStream& stream)
{
    const int unreadBits = stream.GetNumberOfUnreadBits();
    if (unreadBits <= 0 || unreadBits % 8 != 0 ||
        unreadBits / 8 > static_cast<int>(protocol::kMaximumFrameBytes))
    {
        return false;
    }

    std::vector<std::uint8_t> bytes(static_cast<std::size_t>(unreadBits / 8));
    if (!stream.ReadBits(bytes.data(), unreadBits))
        return false;

    const protocol::DecodeResult decoded = protocol::decodeFrame(bytes);
    if (!decoded)
    {
        core_->printLn("[OpenMP+] Rejected malformed frame from player %d: %s.", player.getID(),
                       protocol::toString(decoded.error));
        return false;
    }

    sessions_.expireOlderThan(kMaximumSessionIdle);
    if (!rateLimiter_.allow(rateKey(player.getID(), decoded.frame.header.messageType),
                            ratePolicy(decoded.frame.header.messageType)))
    {
        core_->printLn("[OpenMP+] Rate limit rejected player %d message %u.", player.getID(),
                       static_cast<unsigned>(decoded.frame.header.messageType));
        return false;
    }

    switch (decoded.frame.header.messageType)
    {
    case protocol::MessageType::Hello:
        return handleHello(player, decoded.frame);
    case protocol::MessageType::Ping:
        return handlePing(player, decoded.frame);
    default:
        return false;
    }
}

bool OpenMPPlusComponent::isReady(int playerId) const
{
    return sessions_.isReady(playerId, kMaximumSessionIdle);
}

bool OpenMPPlusComponent::handleHello(IPlayer& player, const protocol::Frame& frame)
{
    if (frame.header.sessionId != 0 || frame.header.sequence != 0)
        return false;

    protocol::ClientHello hello;
    if (!protocol::decodeClientHello(frame.payload, hello))
        return false;

    constexpr std::uint64_t serverCapabilities = static_cast<std::uint64_t>(
        protocol::Capability::Target | protocol::Capability::UserInterface |
        protocol::Capability::Diagnostics);

    const std::uint64_t accepted = hello.capabilities & serverCapabilities;
    const SessionRegistry::Session session = sessions_.begin(player.getID(), accepted);

    const protocol::ServerWelcome welcome{
        .serverVersion = kVersion, .acceptedCapabilities = accepted, .heartbeatMilliseconds = 5000};
    const std::vector<std::uint8_t> payload = protocol::encodeServerWelcome(welcome);
    const protocol::FrameHeader header{.protocolVersion = protocol::kProtocolVersion,
                                       .messageType = protocol::MessageType::Welcome,
                                       .flags = 0,
                                       .sessionId = session.id,
                                       .sequence = 0,
                                       .requestId = frame.header.requestId};

    if (!sendFrame(player, header, payload))
    {
        sessions_.end(player.getID());
        return false;
    }

    core_->printLn("[OpenMP+] Player %d completed protocol handshake.", player.getID());
    notifyReady(player.getID());
    return true;
}

bool OpenMPPlusComponent::handlePing(IPlayer& player, const protocol::Frame& frame)
{
    if (sessions_.validate(player.getID(), frame.header.sessionId, frame.header.sequence) !=
        SessionRegistry::Validation::Accepted)
    {
        return false;
    }

    protocol::FrameHeader response = frame.header;
    response.messageType = protocol::MessageType::Pong;
    return sendFrame(player, response, frame.payload);
}

bool OpenMPPlusComponent::sendFrame(IPlayer& player, const protocol::FrameHeader& header,
                                    std::span<const std::uint8_t> payload)
{
    std::vector<std::uint8_t> frame = protocol::encodeFrame(header, payload);
    return player.sendRPC(protocol::kRpcId, Span<std::uint8_t>(frame.data(), frame.size() * 8), 0);
}

void OpenMPPlusComponent::notifyReady(int playerId)
{
    for (IPawnScript* script : scripts_)
    {
        int publicIndex{};
        if (script->FindPublic("OnPlayerOpenMPPlusReady", &publicIndex) == AMX_ERR_NONE)
            script->Call("OnPlayerOpenMPPlusReady", DefaultReturnValue_True, playerId);
    }
}
} // namespace omp_plus::server
