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

bool versionAtLeast(Version version, Version minimum)
{
    if (version.major != minimum.major)
        return version.major > minimum.major;
    if (version.minor != minimum.minor)
        return version.minor > minimum.minor;
    return version.patch >= minimum.patch;
}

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
    case protocol::MessageType::TargetMode:
        return {20, 10s};
    case protocol::MessageType::TargetSelect:
        return {6, 10s};
    case protocol::MessageType::UiDocumentClose:
        return {8, 10s};
    case protocol::MessageType::UiDocumentAction:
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
    limiter.erase(rateKey(playerId, protocol::MessageType::TargetContext));
    limiter.erase(rateKey(playerId, protocol::MessageType::TargetClear));
    limiter.erase(rateKey(playerId, protocol::MessageType::TargetMode));
    limiter.erase(rateKey(playerId, protocol::MessageType::TargetSelect));
    limiter.erase(rateKey(playerId, protocol::MessageType::UiDocumentOpen));
    limiter.erase(rateKey(playerId, protocol::MessageType::UiDocumentClose));
    limiter.erase(rateKey(playerId, protocol::MessageType::UiDocumentAction));
    limiter.erase(rateKey(playerId, protocol::MessageType::VehicleState));
    limiter.erase(rateKey(playerId, protocol::MessageType::VehicleClear));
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
    targets_.clearAll();
    documents_.clearAll();
    vehicles_.clearAll();
    rateLimiter_.clear();
}

void OpenMPPlusComponent::onPlayerConnect(IPlayer& player)
{
    sessions_.end(player.getID());
    static_cast<void>(targets_.clear(player.getID()));
    static_cast<void>(documents_.clear(player.getID()));
    static_cast<void>(vehicles_.clear(player.getID()));
    clearPlayerRateLimits(rateLimiter_, player.getID());
}

void OpenMPPlusComponent::onPlayerDisconnect(IPlayer& player, PeerDisconnectReason)
{
    sessions_.end(player.getID());
    static_cast<void>(targets_.clear(player.getID()));
    static_cast<void>(documents_.clear(player.getID()));
    static_cast<void>(vehicles_.clear(player.getID()));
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
    case protocol::MessageType::TargetMode:
        return handleTargetMode(player, decoded.frame);
    case protocol::MessageType::TargetSelect:
        return handleTargetSelection(player, decoded.frame);
    case protocol::MessageType::UiDocumentClose:
        return handleDocumentClose(player, decoded.frame);
    case protocol::MessageType::UiDocumentAction:
        return handleDocumentAction(player, decoded.frame);
    default:
        return false;
    }
}

bool OpenMPPlusComponent::isReady(int playerId) const
{
    return sessions_.isReady(playerId, kMaximumSessionIdle);
}

bool OpenMPPlusComponent::beginTarget(int playerId, std::uint32_t targetId, std::string title,
                                      std::uint16_t lifetimeMilliseconds, std::uint16_t flags)
{
    if (!isReady(playerId))
        return false;
    const std::optional<SessionRegistry::Session> session = sessions_.get(playerId);
    if (!session ||
        (session->capabilities & static_cast<std::uint64_t>(protocol::Capability::Target)) == 0)
    {
        return false;
    }
    return targets_.begin(playerId, targetId, std::move(title), lifetimeMilliseconds, flags);
}

bool OpenMPPlusComponent::addTargetOption(int playerId, std::uint32_t targetId,
                                          protocol::TargetOption option)
{
    return targets_.addOption(playerId, targetId, std::move(option));
}

bool OpenMPPlusComponent::publishTarget(int playerId, std::uint32_t targetId)
{
    if (!core_ || !isReady(playerId))
        return false;
    IPlayer* player = core_->getPlayers().get(playerId);
    const std::optional<protocol::TargetContext> context = targets_.publish(playerId, targetId);
    if (!player || !context)
        return false;

    const std::vector<std::uint8_t> payload = protocol::encodeTargetContext(*context);
    if (sendApplicationFrame(*player, protocol::MessageType::TargetContext, payload))
        return true;

    static_cast<void>(targets_.clear(playerId));
    return false;
}

bool OpenMPPlusComponent::clearTarget(int playerId)
{
    if (!core_)
        return false;
    IPlayer* player = core_->getPlayers().get(playerId);
    if (!player || !isReady(playerId))
        return false;

    const std::uint64_t contextId = targets_.clear(playerId).value_or(0);
    const std::vector<std::uint8_t> payload = protocol::encodeTargetClear(contextId);
    return sendApplicationFrame(*player, protocol::MessageType::TargetClear, payload);
}

bool OpenMPPlusComponent::beginDocument(int playerId, std::uint32_t documentId,
                                        std::string title,
                                        std::uint32_t lifetimeMilliseconds)
{
    if (!isReady(playerId))
        return false;
    const std::optional<SessionRegistry::Session> session = sessions_.get(playerId);
    if (!session ||
        (session->capabilities &
         static_cast<std::uint64_t>(protocol::Capability::UserInterface)) == 0)
    {
        return false;
    }
    return documents_.begin(playerId, documentId, std::move(title), lifetimeMilliseconds);
}

bool OpenMPPlusComponent::addDocumentSlot(int playerId, std::uint32_t documentId,
                                          protocol::UiDocumentSlot slot)
{
    return documents_.addSlot(playerId, documentId, std::move(slot));
}

bool OpenMPPlusComponent::addDocumentAction(int playerId, std::uint32_t documentId,
                                            protocol::UiDocumentAction action)
{
    return documents_.addAction(playerId, documentId, std::move(action));
}

bool OpenMPPlusComponent::publishDocument(int playerId, std::uint32_t documentId)
{
    if (!core_ || !isReady(playerId))
        return false;
    IPlayer* player = core_->getPlayers().get(playerId);
    const std::optional<protocol::UiDocumentOpen> document =
        documents_.publish(playerId, documentId);
    if (!player || !document)
        return false;

    const std::vector<std::uint8_t> payload = protocol::encodeUiDocumentOpen(*document);
    if (sendApplicationFrame(*player, protocol::MessageType::UiDocumentOpen, payload))
        return true;

    static_cast<void>(documents_.clear(playerId));
    return false;
}

bool OpenMPPlusComponent::closeDocument(int playerId)
{
    if (!core_)
        return false;
    IPlayer* player = core_->getPlayers().get(playerId);
    if (!player || !isReady(playerId))
        return false;

    const std::uint64_t documentSessionId = documents_.clear(playerId).value_or(0);
    return sendApplicationFrame(*player, protocol::MessageType::UiDocumentClose,
                                protocol::encodeUiDocumentClose(documentSessionId));
}

bool OpenMPPlusComponent::setVehicleState(int playerId, protocol::VehicleState state)
{
    if (!core_ || !isReady(playerId))
        return false;
    const std::optional<SessionRegistry::Session> session = sessions_.get(playerId);
    IPlayer* player = core_->getPlayers().get(playerId);
    if (!session || !player ||
        (session->capabilities &
         static_cast<std::uint64_t>(protocol::Capability::Vehicle)) == 0 ||
        !vehicles_.set(playerId, state))
    {
        return false;
    }

    if (sendApplicationFrame(*player, protocol::MessageType::VehicleState,
                             protocol::encodeVehicleState(state)))
    {
        return true;
    }
    static_cast<void>(vehicles_.clear(playerId));
    return false;
}

bool OpenMPPlusComponent::clearVehicleState(int playerId)
{
    if (!core_ || !isReady(playerId))
        return false;
    IPlayer* player = core_->getPlayers().get(playerId);
    if (!player)
        return false;
    const std::uint32_t vehicleId = vehicles_.clear(playerId).value_or(0);
    return sendApplicationFrame(*player, protocol::MessageType::VehicleClear,
                                protocol::encodeVehicleClear(vehicleId));
}

std::uint64_t OpenMPPlusComponent::playerCapabilities(int playerId) const
{
    const std::optional<SessionRegistry::Session> session = sessions_.get(playerId);
    return session ? session->capabilities : 0;
}

std::string OpenMPPlusComponent::pawnString(AMX* amx, cell address, std::size_t maximumBytes) const
{
    const auto iterator = std::find_if(scripts_.begin(), scripts_.end(), [amx](IPawnScript* script)
                                       { return script && script->GetAMX() == amx; });
    if (iterator == scripts_.end())
        return {};

    cell* physical{};
    int length{};
    IPawnScript* script = *iterator;
    if (script->GetAddr(address, &physical) != AMX_ERR_NONE || !physical ||
        script->StrLen(physical, &length) != AMX_ERR_NONE || length < 0)
    {
        return {};
    }

    const std::size_t bounded =
        std::min<std::size_t>(static_cast<std::size_t>(length), maximumBytes);
    std::vector<char> buffer(bounded + 1);
    if (script->GetString(buffer.data(), physical, false, buffer.size()) != AMX_ERR_NONE)
        return {};
    return std::string(buffer.data(), bounded);
}

bool OpenMPPlusComponent::writePawnVersion(AMX* amx, cell majorAddress,
                                           cell minorAddress, cell patchAddress) const
{
    const auto iterator = std::find_if(scripts_.begin(), scripts_.end(), [amx](IPawnScript* script)
                                       { return script && script->GetAMX() == amx; });
    if (iterator == scripts_.end())
        return false;

    cell* major{};
    cell* minor{};
    cell* patch{};
    IPawnScript* script = *iterator;
    if (script->GetAddr(majorAddress, &major) != AMX_ERR_NONE || !major ||
        script->GetAddr(minorAddress, &minor) != AMX_ERR_NONE || !minor ||
        script->GetAddr(patchAddress, &patch) != AMX_ERR_NONE || !patch)
    {
        return false;
    }
    *major = kVersion.major;
    *minor = kVersion.minor;
    *patch = kVersion.patch;
    return true;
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
        protocol::Capability::Vehicle | protocol::Capability::Diagnostics);

    std::uint64_t accepted = hello.capabilities & serverCapabilities;
    if (!versionAtLeast(hello.clientVersion, {0, 3, 0}))
        accepted &= ~static_cast<std::uint64_t>(protocol::Capability::Target);
    if (!versionAtLeast(hello.clientVersion, {0, 5, 0}))
        accepted &= ~static_cast<std::uint64_t>(protocol::Capability::UserInterface);
    if (!versionAtLeast(hello.clientVersion, {1, 0, 0}))
        accepted &= ~static_cast<std::uint64_t>(protocol::Capability::Vehicle);
    static_cast<void>(targets_.clear(player.getID()));
    static_cast<void>(documents_.clear(player.getID()));
    static_cast<void>(vehicles_.clear(player.getID()));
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

bool OpenMPPlusComponent::handleTargetMode(IPlayer& player, const protocol::Frame& frame)
{
    if (sessions_.validate(player.getID(), frame.header.sessionId, frame.header.sequence) !=
        SessionRegistry::Validation::Accepted)
    {
        return false;
    }

    protocol::TargetMode mode;
    if (!protocol::decodeTargetMode(frame.payload, mode) ||
        targets_.validateContext(player.getID(), mode.contextId, mode.targetId) !=
            TargetRegistry::Validation::Accepted)
    {
        return false;
    }

    notifyTargetMode(player.getID(), mode.targetId, mode.opened);
    return true;
}

bool OpenMPPlusComponent::handleTargetSelection(IPlayer& player, const protocol::Frame& frame)
{
    if (sessions_.validate(player.getID(), frame.header.sessionId, frame.header.sequence) !=
        SessionRegistry::Validation::Accepted)
    {
        return false;
    }

    protocol::TargetSelection selection;
    if (!protocol::decodeTargetSelection(frame.payload, selection))
        return false;

    const TargetRegistry::SelectionResult result = targets_.select(player.getID(), selection);
    if (result.validation != TargetRegistry::Validation::Accepted)
        return false;

    static_cast<void>(sendApplicationFrame(player, protocol::MessageType::TargetClear,
                                           protocol::encodeTargetClear(selection.contextId)));
    notifyTargetSelection(player.getID(), selection.targetId, selection.optionId);
    return true;
}

bool OpenMPPlusComponent::handleDocumentClose(IPlayer& player,
                                               const protocol::Frame& frame)
{
    if (sessions_.validate(player.getID(), frame.header.sessionId, frame.header.sequence) !=
        SessionRegistry::Validation::Accepted)
    {
        return false;
    }

    std::uint64_t documentSessionId{};
    if (!protocol::decodeUiDocumentClose(frame.payload, documentSessionId) ||
        documentSessionId == 0 ||
        !documents_.clear(player.getID(), documentSessionId).has_value())
    {
        return false;
    }
    return true;
}

bool OpenMPPlusComponent::handleDocumentAction(IPlayer& player,
                                                const protocol::Frame& frame)
{
    if (sessions_.validate(player.getID(), frame.header.sessionId, frame.header.sequence) !=
        SessionRegistry::Validation::Accepted)
    {
        return false;
    }

    protocol::UiDocumentActionRequest request;
    if (!protocol::decodeUiDocumentAction(frame.payload, request))
        return false;

    const DocumentRegistry::ActionResult result =
        documents_.perform(player.getID(), request);
    if (result.validation != DocumentRegistry::Validation::Accepted)
        return false;

    if (result.documentClosed)
    {
        static_cast<void>(sendApplicationFrame(
            player, protocol::MessageType::UiDocumentClose,
            protocol::encodeUiDocumentClose(request.documentSessionId)));
    }
    notifyDocumentAction(player.getID(), request);
    return true;
}

bool OpenMPPlusComponent::sendApplicationFrame(IPlayer& player, protocol::MessageType message,
                                               std::span<const std::uint8_t> payload)
{
    const std::optional<SessionRegistry::Session> session = sessions_.get(player.getID());
    const std::optional<std::uint32_t> sequence = sessions_.nextOutboundSequence(player.getID());
    if (!session || !sequence)
        return false;

    const protocol::FrameHeader header{.protocolVersion = protocol::kProtocolVersion,
                                       .messageType = message,
                                       .flags = 0,
                                       .sessionId = session->id,
                                       .sequence = *sequence,
                                       .requestId = 0};
    return sendFrame(player, header, payload);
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

void OpenMPPlusComponent::notifyTargetMode(int playerId, std::uint32_t targetId, bool opened)
{
    for (IPawnScript* script : scripts_)
    {
        int publicIndex{};
        if (script->FindPublic("OnPlayerOpenMPPlusTargetMode", &publicIndex) == AMX_ERR_NONE)
        {
            script->Call("OnPlayerOpenMPPlusTargetMode", DefaultReturnValue_True, playerId,
                         static_cast<int>(targetId), opened ? 1 : 0);
        }
    }
}

void OpenMPPlusComponent::notifyTargetSelection(int playerId, std::uint32_t targetId,
                                                std::uint32_t optionId)
{
    for (IPawnScript* script : scripts_)
    {
        int publicIndex{};
        if (script->FindPublic("OnPlayerOpenMPPlusTargetSelect", &publicIndex) == AMX_ERR_NONE)
        {
            script->Call("OnPlayerOpenMPPlusTargetSelect", DefaultReturnValue_True, playerId,
                         static_cast<int>(targetId), static_cast<int>(optionId));
        }
    }
}

void OpenMPPlusComponent::notifyDocumentAction(
    int playerId, const protocol::UiDocumentActionRequest& request)
{
    for (IPawnScript* script : scripts_)
    {
        int publicIndex{};
        if (script->FindPublic("OnPlayerOpenMPPlusDocumentAction", &publicIndex) ==
            AMX_ERR_NONE)
        {
            script->Call("OnPlayerOpenMPPlusDocumentAction", DefaultReturnValue_True,
                         playerId, static_cast<int>(request.documentId),
                         static_cast<int>(request.actionId),
                         static_cast<int>(request.slotId),
                         StringView(request.payload.data(), request.payload.size()));
        }
    }
}
} // namespace omp_plus::server
