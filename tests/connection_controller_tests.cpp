#include "test_support.hpp"

#include "openmp_plus/connection_controller.hpp"

#include <chrono>
#include <cstdint>
#include <deque>
#include <utility>
#include <vector>

namespace
{
class FakeTransport final : public omp_plus::IClientTransport
{
  public:
    omp_plus::TransportSnapshot refresh() override
    {
        return snapshot;
    }

    bool send(std::span<const std::uint8_t> frame) override
    {
        if (!sendSucceeds)
            return false;
        sent.emplace_back(frame.begin(), frame.end());
        return true;
    }

    bool receive(std::vector<std::uint8_t>& frame) override
    {
        if (incoming.empty())
            return false;
        frame = std::move(incoming.front());
        incoming.pop_front();
        return true;
    }

    void stop() noexcept override
    {
        stopped = true;
    }

    omp_plus::TransportSnapshot snapshot{};
    bool sendSucceeds{true};
    bool stopped{};
    std::vector<std::vector<std::uint8_t>> sent;
    std::deque<std::vector<std::uint8_t>> incoming;
};

omp_plus::protocol::Frame decodeSent(const FakeTransport& transport, std::size_t index)
{
    const omp_plus::protocol::DecodeResult decoded =
        omp_plus::protocol::decodeFrame(transport.sent.at(index));
    OMP_REQUIRE(decoded);
    return decoded.frame;
}

std::vector<std::uint8_t> welcomeFor(const omp_plus::protocol::Frame& hello,
                                     std::uint64_t sessionId,
                                     std::uint32_t heartbeatMilliseconds = 1000)
{
    using namespace omp_plus;
    using namespace omp_plus::protocol;

    const ServerWelcome welcome{.serverVersion = kVersion,
                                .acceptedCapabilities = static_cast<std::uint64_t>(
                                    Capability::Target | Capability::UserInterface |
                                    Capability::Vehicle | Capability::Diagnostics),
                                .heartbeatMilliseconds = heartbeatMilliseconds};
    const FrameHeader header{.protocolVersion = kProtocolVersion,
                             .messageType = MessageType::Welcome,
                             .flags = 0,
                             .sessionId = sessionId,
                             .sequence = 0,
                             .requestId = hello.header.requestId};
    return encodeFrame(header, encodeServerWelcome(welcome));
}
} // namespace

void runConnectionControllerTests()
{
    using namespace std::chrono_literals;
    using namespace omp_plus;
    using namespace omp_plus::protocol;

    const ConnectionController::Clock::time_point start{};
    FakeTransport transport;
    ConnectionController controller(transport);
    controller.start(start);
    controller.tick(start);
    OMP_REQUIRE(controller.state() == ConnectionController::State::WaitingForTransport);
    OMP_REQUIRE(transport.sent.empty());

    transport.snapshot = {.available = true, .connected = true, .generation = 1, .profile = "test"};
    controller.tick(start + 10ms);
    OMP_REQUIRE(controller.state() == ConnectionController::State::Handshaking);
    OMP_REQUIRE(transport.sent.size() == 1);

    const Frame hello = decodeSent(transport, 0);
    OMP_REQUIRE(hello.header.messageType == MessageType::Hello);
    OMP_REQUIRE(hello.header.sessionId == 0);
    OMP_REQUIRE(hello.header.sequence == 0);

    transport.incoming.push_back(welcomeFor(hello, 42));
    controller.tick(start + 20ms);
    OMP_REQUIRE(controller.state() == ConnectionController::State::Ready);
    OMP_REQUIRE(controller.sessionId() == 42);
    OMP_REQUIRE(controller.heartbeatInterval() == 1s);

    controller.tick(start + 1020ms);
    OMP_REQUIRE(transport.sent.size() == 2);
    const Frame ping = decodeSent(transport, 1);
    OMP_REQUIRE(ping.header.messageType == MessageType::Ping);
    OMP_REQUIRE(ping.header.sessionId == 42);
    OMP_REQUIRE(ping.header.sequence == 1);

    FrameHeader pongHeader = ping.header;
    pongHeader.messageType = MessageType::Pong;
    transport.incoming.push_back(encodeFrame(pongHeader, {}));
    controller.tick(start + 1030ms);
    OMP_REQUIRE(controller.state() == ConnectionController::State::Ready);

    controller.tick(start + 5s);
    OMP_REQUIRE(controller.state() == ConnectionController::State::Handshaking);
    OMP_REQUIRE(controller.diagnostics().lastError ==
                    ConnectionController::Error::HeartbeatTimeout ||
                controller.diagnostics().lastError == ConnectionController::Error::None);

    controller.stop();
    OMP_REQUIRE(controller.state() == ConnectionController::State::Stopped);
    OMP_REQUIRE(transport.stopped);

    FakeTransport cyclingTransport;
    ConnectionController cyclingController(cyclingTransport);
    cyclingController.start(start);
    auto now = start;
    for (std::uint64_t cycle = 1; cycle <= 100; ++cycle)
    {
        now += 10ms;
        cyclingTransport.snapshot = {
            .available = true, .connected = true, .generation = cycle, .profile = "test"};
        cyclingController.tick(now);
        const Frame cycleHello = decodeSent(cyclingTransport, static_cast<std::size_t>(cycle - 1));
        cyclingTransport.incoming.push_back(welcomeFor(cycleHello, 1000 + cycle));
        now += 10ms;
        cyclingController.tick(now);
        OMP_REQUIRE(cyclingController.state() == ConnectionController::State::Ready);

        cyclingTransport.snapshot.connected = false;
        now += 10ms;
        cyclingController.tick(now);
        OMP_REQUIRE(cyclingController.state() == ConnectionController::State::WaitingForTransport);
        OMP_REQUIRE(cyclingController.sessionId() == 0);
    }
    OMP_REQUIRE(cyclingController.diagnostics().handshakes == 100);

    FakeTransport applicationTransport;
    applicationTransport.snapshot = {
        .available = true, .connected = true, .generation = 1, .profile = "test"};
    ConnectionController applicationController(applicationTransport);
    std::vector<Frame> applicationFrames;
    applicationController.setApplicationHandler(
        [&applicationFrames](const Frame& frame, ConnectionController::Clock::time_point)
        { applicationFrames.push_back(frame); });
    applicationController.start(start);
    applicationController.tick(start);
    const Frame applicationHello = decodeSent(applicationTransport, 0);
    applicationTransport.incoming.push_back(welcomeFor(applicationHello, 500));
    applicationController.tick(start + 1ms);
    OMP_REQUIRE(applicationController.state() == ConnectionController::State::Ready);

    const TargetContext target{.contextId = 77,
                               .targetId = 88,
                               .lifetimeMilliseconds = 1000,
                               .flags = 0,
                               .title = "Target",
                               .options = {{.id = 1, .enabled = true, .label = "Use"}}};
    const FrameHeader targetHeader{.protocolVersion = kProtocolVersion,
                                   .messageType = MessageType::TargetContext,
                                   .flags = 0,
                                   .sessionId = 500,
                                   .sequence = 1,
                                   .requestId = 0};
    applicationTransport.incoming.push_back(encodeFrame(targetHeader, encodeTargetContext(target)));
    applicationController.tick(start + 2ms);
    OMP_REQUIRE(applicationFrames.size() == 1);

    applicationTransport.incoming.push_back(encodeFrame(targetHeader, encodeTargetContext(target)));
    applicationController.tick(start + 3ms);
    OMP_REQUIRE(applicationFrames.size() == 1);
    OMP_REQUIRE(applicationController.diagnostics().framesRejected == 1);

    const TargetMode mode{.contextId = 77, .targetId = 88, .opened = true};
    OMP_REQUIRE(applicationController.sendApplication(MessageType::TargetMode,
                                                      encodeTargetMode(mode), start + 4ms));
    const Frame sentMode = decodeSent(applicationTransport, 1);
    OMP_REQUIRE(sentMode.header.messageType == MessageType::TargetMode);
    OMP_REQUIRE(sentMode.header.sessionId == 500);
    OMP_REQUIRE(sentMode.header.sequence == 1);

    const UiDocumentOpen document{
        .documentSessionId = 900,
        .documentId = 901,
        .lifetimeMilliseconds = 30000,
        .title = "Storage",
        .slots = {{.id = 1, .enabled = true, .label = "Bag", .value = "Water"}},
        .actions = {{.id = 2, .slotId = 1, .flags = 0, .enabled = true, .label = "Take"}}};
    const FrameHeader documentHeader{.protocolVersion = kProtocolVersion,
                                     .messageType = MessageType::UiDocumentOpen,
                                     .flags = 0,
                                     .sessionId = 500,
                                     .sequence = 2,
                                     .requestId = 0};
    applicationTransport.incoming.push_back(
        encodeFrame(documentHeader, encodeUiDocumentOpen(document)));
    applicationController.tick(start + 5ms);
    OMP_REQUIRE(applicationFrames.size() == 2);
    OMP_REQUIRE(applicationFrames.back().header.messageType ==
                MessageType::UiDocumentOpen);

    const UiDocumentActionRequest action{.documentSessionId = 900,
                                         .documentId = 901,
                                         .actionId = 2,
                                         .slotId = 1,
                                         .payload = {}};
    OMP_REQUIRE(applicationController.sendApplication(
        MessageType::UiDocumentAction, encodeUiDocumentAction(action), start + 6ms));
    const Frame sentAction = decodeSent(applicationTransport, 2);
    OMP_REQUIRE(sentAction.header.messageType == MessageType::UiDocumentAction);
    OMP_REQUIRE(sentAction.header.sessionId == 500);
    OMP_REQUIRE(sentAction.header.sequence == 2);

    const VehicleState vehicle{.vehicleId = 411,
                               .lifetimeMilliseconds = 2000,
                               .speedKph = 120,
                               .healthPercent = 90,
                               .fuelPercent = 45,
                               .flags = static_cast<std::uint16_t>(VehicleFlag::Engine)};
    const FrameHeader vehicleHeader{.protocolVersion = kProtocolVersion,
                                    .messageType = MessageType::VehicleState,
                                    .flags = 0,
                                    .sessionId = 500,
                                    .sequence = 3,
                                    .requestId = 0};
    applicationTransport.incoming.push_back(
        encodeFrame(vehicleHeader, encodeVehicleState(vehicle)));
    applicationController.tick(start + 7ms);
    OMP_REQUIRE(applicationFrames.size() == 3);
    OMP_REQUIRE(applicationFrames.back().header.messageType == MessageType::VehicleState);
}
