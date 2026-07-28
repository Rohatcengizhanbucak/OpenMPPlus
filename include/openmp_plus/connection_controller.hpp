#pragma once

#include "openmp_plus/client_transport.hpp"
#include "openmp_plus/protocol.hpp"
#include "openmp_plus/rate_limiter.hpp"

#include <chrono>
#include <cstdint>
#include <functional>
#include <optional>

namespace omp_plus
{
class ConnectionController
{
  public:
    using Clock = std::chrono::steady_clock;
    using ApplicationHandler = std::function<void(const protocol::Frame&, Clock::time_point)>;

    enum class State
    {
        Stopped,
        WaitingForTransport,
        Handshaking,
        Ready
    };

    enum class Error
    {
        None,
        SendFailed,
        MalformedFrame,
        UnexpectedFrame,
        InvalidWelcome,
        HeartbeatTimeout,
        RateLimited
    };

    struct Config
    {
        Clock::duration helloRetry{std::chrono::seconds(3)};
        Clock::duration welcomeTimeout{std::chrono::seconds(8)};
        Clock::duration minimumHeartbeat{std::chrono::seconds(1)};
        Clock::duration maximumHeartbeat{std::chrono::seconds(60)};
        std::uint32_t timeoutHeartbeats{3};
    };

    struct Diagnostics
    {
        std::uint64_t transportGenerations{};
        std::uint64_t handshakes{};
        std::uint64_t reconnects{};
        std::uint64_t framesSent{};
        std::uint64_t framesReceived{};
        std::uint64_t framesRejected{};
        std::uint64_t rateLimited{};
        Error lastError{Error::None};
    };

    explicit ConnectionController(IClientTransport& transport);
    ConnectionController(IClientTransport& transport, Config config);

    void start(Clock::time_point now = Clock::now());
    void tick(Clock::time_point now = Clock::now());
    void stop() noexcept;
    void setApplicationHandler(ApplicationHandler handler);
    [[nodiscard]] bool sendApplication(protocol::MessageType message,
                                       std::span<const std::uint8_t> payload,
                                       Clock::time_point now = Clock::now());

    [[nodiscard]] State state() const;
    [[nodiscard]] std::uint64_t sessionId() const;
    [[nodiscard]] std::uint64_t acceptedCapabilities() const;
    [[nodiscard]] Clock::duration heartbeatInterval() const;
    [[nodiscard]] const Diagnostics& diagnostics() const;

  private:
    void resetSession(State nextState);
    void handleFrame(std::span<const std::uint8_t> bytes, Clock::time_point now);
    [[nodiscard]] bool sendHello(Clock::time_point now);
    [[nodiscard]] bool sendPing(Clock::time_point now);
    [[nodiscard]] bool sendFrame(const protocol::FrameHeader& header,
                                 std::span<const std::uint8_t> payload, RateLimiter::Policy policy,
                                 Clock::time_point now);

    IClientTransport& transport_;
    Config config_;
    State state_{State::Stopped};
    Diagnostics diagnostics_;
    RateLimiter rateLimiter_;
    ApplicationHandler applicationHandler_;
    std::uint64_t transportGeneration_{};
    std::uint64_t sessionId_{};
    std::uint64_t acceptedCapabilities_{};
    std::uint32_t nextSequence_{1};
    std::uint32_t nextRequestId_{1};
    std::uint32_t helloRequestId_{};
    std::uint32_t lastServerSequence_{};
    Clock::duration heartbeatInterval_{std::chrono::seconds(5)};
    std::optional<Clock::time_point> lastHello_;
    std::optional<Clock::time_point> lastPing_;
    std::optional<Clock::time_point> lastReceive_;
};

[[nodiscard]] const char* toString(ConnectionController::State state);
[[nodiscard]] const char* toString(ConnectionController::Error error);
} // namespace omp_plus
