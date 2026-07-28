#include "openmp_plus/connection_controller.hpp"

#include "openmp_plus/version.hpp"

#include <algorithm>
#include <array>
#include <limits>
#include <utility>

namespace omp_plus
{
namespace
{
constexpr std::size_t kMaximumFramesPerTick = 64;

std::uint64_t clientCapabilities()
{
    using protocol::Capability;
    return static_cast<std::uint64_t>(Capability::Target | Capability::UserInterface |
                                      Capability::Vehicle | Capability::Build |
                                      Capability::Diagnostics);
}
} // namespace

ConnectionController::ConnectionController(IClientTransport& transport)
    : ConnectionController(transport, Config{})
{
}

ConnectionController::ConnectionController(IClientTransport& transport, Config config)
    : transport_(transport), config_(config)
{
}

void ConnectionController::start(Clock::time_point)
{
    if (state_ != State::Stopped)
        return;

    diagnostics_ = {};
    transportGeneration_ = 0;
    resetSession(State::WaitingForTransport);
}

void ConnectionController::tick(Clock::time_point now)
{
    if (state_ == State::Stopped)
        return;

    const TransportSnapshot snapshot = transport_.refresh();
    if (!snapshot.available || !snapshot.connected)
    {
        if (state_ != State::WaitingForTransport)
        {
            ++diagnostics_.reconnects;
            resetSession(State::WaitingForTransport);
        }
        return;
    }

    if (snapshot.generation != transportGeneration_)
    {
        if (transportGeneration_ != 0)
            ++diagnostics_.reconnects;
        transportGeneration_ = snapshot.generation;
        ++diagnostics_.transportGenerations;
        resetSession(State::WaitingForTransport);
    }

    std::vector<std::uint8_t> frame;
    for (std::size_t index = 0; index < kMaximumFramesPerTick && transport_.receive(frame); ++index)
    {
        ++diagnostics_.framesReceived;
        handleFrame(frame, now);
        frame.clear();
    }

    if (state_ == State::WaitingForTransport)
    {
        if (!lastHello_ || now - *lastHello_ >= config_.helloRetry)
            static_cast<void>(sendHello(now));
        return;
    }

    if (state_ == State::Handshaking)
    {
        if (lastHello_ && now - *lastHello_ >= config_.welcomeTimeout)
        {
            state_ = State::WaitingForTransport;
            lastHello_.reset();
        }
        return;
    }

    const Clock::duration timeout =
        heartbeatInterval_ * std::max<std::uint32_t>(config_.timeoutHeartbeats, 2);
    if (lastReceive_ && now - *lastReceive_ >= timeout)
    {
        diagnostics_.lastError = Error::HeartbeatTimeout;
        ++diagnostics_.reconnects;
        resetSession(State::WaitingForTransport);
        static_cast<void>(sendHello(now));
        return;
    }

    if (!lastPing_ || now - *lastPing_ >= heartbeatInterval_)
        static_cast<void>(sendPing(now));
}

void ConnectionController::stop() noexcept
{
    if (state_ == State::Stopped)
        return;

    transport_.stop();
    rateLimiter_.clear();
    transportGeneration_ = 0;
    resetSession(State::Stopped);
}

void ConnectionController::setApplicationHandler(ApplicationHandler handler)
{
    applicationHandler_ = std::move(handler);
}

bool ConnectionController::sendApplication(protocol::MessageType message,
                                           std::span<const std::uint8_t> payload,
                                           Clock::time_point now)
{
    if (state_ != State::Ready || sessionId_ == 0 ||
        (message != protocol::MessageType::TargetMode &&
         message != protocol::MessageType::TargetSelect &&
         message != protocol::MessageType::UiDocumentClose &&
         message != protocol::MessageType::UiDocumentAction))
    {
        return false;
    }

    const std::uint32_t sequence = nextSequence_++;
    if (nextSequence_ == 0)
        nextSequence_ = 1;
    const protocol::FrameHeader header{.protocolVersion = protocol::kProtocolVersion,
                                       .messageType = message,
                                       .flags = 0,
                                       .sessionId = sessionId_,
                                       .sequence = sequence,
                                       .requestId = nextRequestId_++};
    RateLimiter::Policy policy{4, std::chrono::seconds(1)};
    if (message == protocol::MessageType::TargetMode)
        policy = {8, std::chrono::seconds(1)};
    else if (message == protocol::MessageType::UiDocumentAction)
        policy = {8, std::chrono::seconds(1)};
    return sendFrame(header, payload, policy, now);
}

ConnectionController::State ConnectionController::state() const
{
    return state_;
}

std::uint64_t ConnectionController::sessionId() const
{
    return sessionId_;
}

std::uint64_t ConnectionController::acceptedCapabilities() const
{
    return acceptedCapabilities_;
}

ConnectionController::Clock::duration ConnectionController::heartbeatInterval() const
{
    return heartbeatInterval_;
}

const ConnectionController::Diagnostics& ConnectionController::diagnostics() const
{
    return diagnostics_;
}

void ConnectionController::resetSession(State nextState)
{
    state_ = nextState;
    sessionId_ = 0;
    acceptedCapabilities_ = 0;
    nextSequence_ = 1;
    helloRequestId_ = 0;
    lastServerSequence_ = 0;
    heartbeatInterval_ = std::chrono::seconds(5);
    lastHello_.reset();
    lastPing_.reset();
    lastReceive_.reset();
    rateLimiter_.clear();
}

void ConnectionController::handleFrame(std::span<const std::uint8_t> bytes, Clock::time_point now)
{
    const protocol::DecodeResult decoded = protocol::decodeFrame(bytes);
    if (!decoded)
    {
        ++diagnostics_.framesRejected;
        diagnostics_.lastError = Error::MalformedFrame;
        return;
    }

    const protocol::Frame& frame = decoded.frame;
    if (frame.header.messageType == protocol::MessageType::Welcome)
    {
        protocol::ServerWelcome welcome;
        if (state_ != State::Handshaking || frame.header.sessionId == 0 ||
            frame.header.sequence != 0 || frame.header.requestId != helloRequestId_ ||
            !protocol::decodeServerWelcome(frame.payload, welcome))
        {
            ++diagnostics_.framesRejected;
            diagnostics_.lastError = Error::InvalidWelcome;
            return;
        }

        const Clock::duration requestedHeartbeat = std::chrono::duration_cast<Clock::duration>(
            std::chrono::milliseconds(welcome.heartbeatMilliseconds));
        heartbeatInterval_ =
            std::clamp(requestedHeartbeat, config_.minimumHeartbeat, config_.maximumHeartbeat);
        sessionId_ = frame.header.sessionId;
        acceptedCapabilities_ = welcome.acceptedCapabilities;
        state_ = State::Ready;
        lastReceive_ = now;
        lastPing_ = now;
        ++diagnostics_.handshakes;
        diagnostics_.lastError = Error::None;
        return;
    }

    if (frame.header.messageType == protocol::MessageType::Pong && state_ == State::Ready &&
        frame.header.sessionId == sessionId_ && frame.header.sequence > 0)
    {
        lastReceive_ = now;
        diagnostics_.lastError = Error::None;
        return;
    }

    const bool targetMessage =
        frame.header.messageType == protocol::MessageType::TargetContext ||
        frame.header.messageType == protocol::MessageType::TargetClear;
    const bool uiMessage =
        frame.header.messageType == protocol::MessageType::UiDocumentOpen ||
        frame.header.messageType == protocol::MessageType::UiDocumentClose;
    const bool vehicleMessage =
        frame.header.messageType == protocol::MessageType::VehicleState ||
        frame.header.messageType == protocol::MessageType::VehicleClear;
    const bool capabilityAccepted =
        (targetMessage &&
         (acceptedCapabilities_ & static_cast<std::uint64_t>(protocol::Capability::Target)) != 0) ||
        (uiMessage &&
         (acceptedCapabilities_ &
          static_cast<std::uint64_t>(protocol::Capability::UserInterface)) != 0) ||
        (vehicleMessage &&
         (acceptedCapabilities_ &
          static_cast<std::uint64_t>(protocol::Capability::Vehicle)) != 0);
    if ((targetMessage || uiMessage || vehicleMessage) && state_ == State::Ready &&
        frame.header.sessionId == sessionId_ &&
        frame.header.sequence > lastServerSequence_ && applicationHandler_ &&
        capabilityAccepted)
    {
        lastServerSequence_ = frame.header.sequence;
        lastReceive_ = now;
        applicationHandler_(frame, now);
        diagnostics_.lastError = Error::None;
        return;
    }

    ++diagnostics_.framesRejected;
    diagnostics_.lastError = Error::UnexpectedFrame;
}

bool ConnectionController::sendHello(Clock::time_point now)
{
    const protocol::ClientHello hello{.clientVersion = kVersion,
                                      .capabilities = clientCapabilities(),
                                      .buildId = "OpenMPPlus-win32"};
    const std::vector<std::uint8_t> payload = protocol::encodeClientHello(hello);
    helloRequestId_ = nextRequestId_++;
    if (nextRequestId_ == 0)
        nextRequestId_ = 1;

    const protocol::FrameHeader header{.protocolVersion = protocol::kProtocolVersion,
                                       .messageType = protocol::MessageType::Hello,
                                       .flags = 0,
                                       .sessionId = 0,
                                       .sequence = 0,
                                       .requestId = helloRequestId_};
    if (!sendFrame(header, payload, {2, std::chrono::seconds(5)}, now))
    {
        lastHello_ = now;
        return false;
    }

    state_ = State::Handshaking;
    lastHello_ = now;
    return true;
}

bool ConnectionController::sendPing(Clock::time_point now)
{
    if (state_ != State::Ready || sessionId_ == 0)
        return false;

    const std::uint32_t sequence = nextSequence_++;
    if (nextSequence_ == 0)
        nextSequence_ = 1;

    const protocol::FrameHeader header{.protocolVersion = protocol::kProtocolVersion,
                                       .messageType = protocol::MessageType::Ping,
                                       .flags = 0,
                                       .sessionId = sessionId_,
                                       .sequence = sequence,
                                       .requestId = nextRequestId_++};
    if (!sendFrame(header, {}, {4, std::chrono::seconds(1)}, now))
    {
        lastPing_ = now;
        return false;
    }

    lastPing_ = now;
    return true;
}

bool ConnectionController::sendFrame(const protocol::FrameHeader& header,
                                     std::span<const std::uint8_t> payload,
                                     RateLimiter::Policy policy, Clock::time_point now)
{
    const std::uint64_t rateKey = static_cast<std::uint16_t>(header.messageType);
    if (!rateLimiter_.allow(rateKey, policy, now))
    {
        ++diagnostics_.rateLimited;
        diagnostics_.lastError = Error::RateLimited;
        return false;
    }

    const std::vector<std::uint8_t> bytes = protocol::encodeFrame(header, payload);
    if (!transport_.send(bytes))
    {
        diagnostics_.lastError = Error::SendFailed;
        return false;
    }

    ++diagnostics_.framesSent;
    return true;
}

const char* toString(ConnectionController::State state)
{
    switch (state)
    {
    case ConnectionController::State::Stopped:
        return "stopped";
    case ConnectionController::State::WaitingForTransport:
        return "waiting_for_transport";
    case ConnectionController::State::Handshaking:
        return "handshaking";
    case ConnectionController::State::Ready:
        return "ready";
    }
    return "unknown";
}

const char* toString(ConnectionController::Error error)
{
    switch (error)
    {
    case ConnectionController::Error::None:
        return "none";
    case ConnectionController::Error::SendFailed:
        return "send_failed";
    case ConnectionController::Error::MalformedFrame:
        return "malformed_frame";
    case ConnectionController::Error::UnexpectedFrame:
        return "unexpected_frame";
    case ConnectionController::Error::InvalidWelcome:
        return "invalid_welcome";
    case ConnectionController::Error::HeartbeatTimeout:
        return "heartbeat_timeout";
    case ConnectionController::Error::RateLimited:
        return "rate_limited";
    }
    return "unknown";
}
} // namespace omp_plus
