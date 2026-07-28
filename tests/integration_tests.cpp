#include "test_support.hpp"

#include "openmp_plus/client_transport.hpp"
#include "openmp_plus/connection_controller.hpp"
#include "openmp_plus/document_controller.hpp"
#include "openmp_plus/document_registry.hpp"
#include "openmp_plus/input_manager.hpp"
#include "openmp_plus/session_registry.hpp"
#include "openmp_plus/target_controller.hpp"
#include "openmp_plus/target_registry.hpp"
#include "openmp_plus/vehicle_controller.hpp"
#include "openmp_plus/vehicle_registry.hpp"

#include <chrono>
#include <cstdint>
#include <deque>
#include <iostream>
#include <utility>
#include <vector>

namespace
{
class LoopbackTransport final : public omp_plus::IClientTransport
{
  public:
    omp_plus::TransportSnapshot refresh() override
    {
        return {.available = true, .connected = true, .generation = 1, .profile = "integration"};
    }

    bool send(std::span<const std::uint8_t> frame) override
    {
        outbound.emplace_back(frame.begin(), frame.end());
        return true;
    }

    bool receive(std::vector<std::uint8_t>& frame) override
    {
        if (inbound.empty())
            return false;
        frame = std::move(inbound.front());
        inbound.pop_front();
        return true;
    }

    void stop() noexcept override {}

    std::vector<std::vector<std::uint8_t>> outbound;
    std::deque<std::vector<std::uint8_t>> inbound;
};

omp_plus::protocol::Frame decodeFrameOrFail(const std::vector<std::uint8_t>& bytes)
{
    const omp_plus::protocol::DecodeResult decoded =
        omp_plus::protocol::decodeFrame(bytes);
    OMP_REQUIRE(decoded);
    return decoded.frame;
}
} // namespace

int main()
{
    using namespace omp_plus;
    using namespace omp_plus::protocol;
    using namespace std::chrono_literals;

    try
    {
        const auto start = ConnectionController::Clock::time_point{} + 1s;
        constexpr int peerId = 17;
        constexpr std::uint64_t acceptedCapabilities =
            static_cast<std::uint64_t>(Capability::Target | Capability::UserInterface |
                                       Capability::Vehicle | Capability::Diagnostics);

        LoopbackTransport transport;
        ConnectionController connection(transport);
        InputManager input;
        TargetController target(input);
        DocumentController document(input);
        VehicleController vehicle;

        connection.setApplicationHandler(
            [&](const Frame& frame, ConnectionController::Clock::time_point now)
            {
                if (frame.header.messageType == MessageType::TargetContext)
                {
                    TargetContext context;
                    OMP_REQUIRE(decodeTargetContext(frame.payload, context));
                    OMP_REQUIRE(target.applyContext(std::move(context), now));
                }
                else if (frame.header.messageType == MessageType::UiDocumentOpen)
                {
                    UiDocumentOpen opened;
                    OMP_REQUIRE(decodeUiDocumentOpen(frame.payload, opened));
                    OMP_REQUIRE(document.applyOpen(std::move(opened), now));
                }
                else if (frame.header.messageType == MessageType::VehicleState)
                {
                    VehicleState state;
                    OMP_REQUIRE(decodeVehicleState(frame.payload, state));
                    OMP_REQUIRE(vehicle.apply(state, now));
                }
                else
                {
                    OMP_REQUIRE(false);
                }
            });

        connection.start(start);
        connection.tick(start);
        OMP_REQUIRE(transport.outbound.size() == 1);
        const Frame helloFrame = decodeFrameOrFail(transport.outbound.front());
        ClientHello hello;
        OMP_REQUIRE(decodeClientHello(helloFrame.payload, hello));
        OMP_REQUIRE((hello.capabilities & acceptedCapabilities) == acceptedCapabilities);

        SessionRegistry sessions([] { return 0xABCDEF01ULL; });
        const SessionRegistry::Session session =
            sessions.begin(peerId, hello.capabilities & acceptedCapabilities, start);
        const ServerWelcome welcome{.serverVersion = kVersion,
                                    .acceptedCapabilities = session.capabilities,
                                    .heartbeatMilliseconds = 5000};
        transport.inbound.push_back(encodeFrame(
            {.protocolVersion = kProtocolVersion,
             .messageType = MessageType::Welcome,
             .flags = 0,
             .sessionId = session.id,
             .sequence = 0,
             .requestId = helloFrame.header.requestId},
            encodeServerWelcome(welcome)));
        connection.tick(start + 1ms);
        OMP_REQUIRE(connection.state() == ConnectionController::State::Ready);
        OMP_REQUIRE(connection.acceptedCapabilities() == acceptedCapabilities);

        auto sendServerApplication = [&](MessageType type,
                                         std::span<const std::uint8_t> payload,
                                         ConnectionController::Clock::time_point now)
        {
            const auto sequence = sessions.nextOutboundSequence(peerId);
            OMP_REQUIRE(sequence.has_value());
            transport.inbound.push_back(encodeFrame(
                {.protocolVersion = kProtocolVersion,
                 .messageType = type,
                 .flags = 0,
                 .sessionId = session.id,
                 .sequence = *sequence,
                 .requestId = 0},
                payload));
            connection.tick(now);
        };

        TargetRegistry targets([] { return 0x1111ULL; });
        OMP_REQUIRE(targets.begin(peerId, 1001, "Integration target", 5000, 0,
                                  start + 2ms));
        OMP_REQUIRE(targets.addOption(
            peerId, 1001, {.id = 1, .enabled = true, .label = "Use"}));
        const auto targetContext = targets.publish(peerId, 1001, start + 2ms);
        OMP_REQUIRE(targetContext.has_value());
        const auto targetPayload = encodeTargetContext(*targetContext);
        sendServerApplication(MessageType::TargetContext, targetPayload, start + 3ms);

        target.setModeSender(
            [&](const TargetMode& mode, TargetController::Clock::time_point now)
            {
                return connection.sendApplication(MessageType::TargetMode,
                                                  encodeTargetMode(mode), now);
            });
        target.setSelectionSender(
            [&](const TargetSelection& selection, TargetController::Clock::time_point now)
            {
                return connection.sendApplication(MessageType::TargetSelect,
                                                  encodeTargetSelection(selection), now);
            });
        target.tick({.alt = false}, start + 4ms);
        target.tick({.alt = true}, start + 5ms);
        OMP_REQUIRE(target.snapshot(start + 5ms).menuOpen);
        OMP_REQUIRE(target.select(1, start + 6ms));
        OMP_REQUIRE(input.activeLeaseCount() == 0);

        OMP_REQUIRE(transport.outbound.size() == 3);
        const Frame targetModeFrame = decodeFrameOrFail(transport.outbound[1]);
        OMP_REQUIRE(sessions.validate(peerId, targetModeFrame.header.sessionId,
                                      targetModeFrame.header.sequence,
                                      start + 7ms) ==
                    SessionRegistry::Validation::Accepted);
        TargetMode targetMode;
        OMP_REQUIRE(decodeTargetMode(targetModeFrame.payload, targetMode));
        OMP_REQUIRE(targets.validateContext(peerId, targetMode.contextId,
                                            targetMode.targetId, start + 7ms) ==
                    TargetRegistry::Validation::Accepted);

        const Frame selectionFrame = decodeFrameOrFail(transport.outbound[2]);
        OMP_REQUIRE(sessions.validate(peerId, selectionFrame.header.sessionId,
                                      selectionFrame.header.sequence,
                                      start + 8ms) ==
                    SessionRegistry::Validation::Accepted);
        TargetSelection selection;
        OMP_REQUIRE(decodeTargetSelection(selectionFrame.payload, selection));
        OMP_REQUIRE(targets.select(peerId, selection, start + 8ms).validation ==
                    TargetRegistry::Validation::Accepted);

        DocumentRegistry documents([] { return 0x2222ULL; });
        OMP_REQUIRE(documents.begin(peerId, 2001, "Integration storage", 5000,
                                    start + 9ms));
        OMP_REQUIRE(documents.addSlot(
            peerId, 2001,
            {.id = 1, .enabled = true, .label = "Slot", .value = "Water"}));
        OMP_REQUIRE(documents.addAction(
            peerId, 2001,
            {.id = 1,
             .slotId = 1,
             .flags = static_cast<std::uint16_t>(UiActionFlag::CloseOnSuccess),
             .enabled = true,
             .label = "Take"}));
        const auto openedDocument = documents.publish(peerId, 2001, start + 9ms);
        OMP_REQUIRE(openedDocument.has_value());
        const auto documentPayload = encodeUiDocumentOpen(*openedDocument);
        sendServerApplication(MessageType::UiDocumentOpen, documentPayload, start + 10ms);

        document.setActionSender(
            [&](const UiDocumentActionRequest& request,
                DocumentController::Clock::time_point now)
            {
                return connection.sendApplication(MessageType::UiDocumentAction,
                                                  encodeUiDocumentAction(request), now);
            });
        const UiDocumentActionRequest action{
            .documentSessionId = openedDocument->documentSessionId,
            .documentId = openedDocument->documentId,
            .actionId = 1,
            .slotId = 1,
            .payload = {}};
        OMP_REQUIRE(document.perform(action, start + 11ms));
        OMP_REQUIRE(input.activeLeaseCount() == 0);
        const Frame actionFrame = decodeFrameOrFail(transport.outbound.back());
        OMP_REQUIRE(sessions.validate(peerId, actionFrame.header.sessionId,
                                      actionFrame.header.sequence,
                                      start + 12ms) ==
                    SessionRegistry::Validation::Accepted);
        UiDocumentActionRequest decodedAction;
        OMP_REQUIRE(decodeUiDocumentAction(actionFrame.payload, decodedAction));
        const DocumentRegistry::ActionResult actionResult =
            documents.perform(peerId, decodedAction, start + 12ms);
        OMP_REQUIRE(actionResult.validation == DocumentRegistry::Validation::Accepted);
        OMP_REQUIRE(actionResult.documentClosed);

        VehicleRegistry vehicles;
        const VehicleState state{
            .vehicleId = 411,
            .lifetimeMilliseconds = 5000,
            .speedKph = 134,
            .healthPercent = 87,
            .fuelPercent = 42,
            .flags = static_cast<std::uint16_t>(VehicleFlag::Engine | VehicleFlag::Lights)};
        OMP_REQUIRE(vehicles.set(peerId, state));
        const auto vehiclePayload = encodeVehicleState(*vehicles.get(peerId));
        sendServerApplication(MessageType::VehicleState, vehiclePayload, start + 13ms);
        const VehicleController::Snapshot vehicleSnapshot =
            vehicle.snapshot(start + 14ms);
        OMP_REQUIRE(vehicleSnapshot.active);
        OMP_REQUIRE(vehicleSnapshot.vehicleId == 411);
        OMP_REQUIRE(vehicleSnapshot.speedKph == 134);
        OMP_REQUIRE(vehicleSnapshot.engine && vehicleSnapshot.lights);

        connection.stop();
        document.clear();
        target.clear();
        vehicle.clear();
        sessions.end(peerId);
        OMP_REQUIRE(input.activeLeaseCount() == 0);
        OMP_REQUIRE(!sessions.get(peerId).has_value());
        return 0;
    }
    catch (const std::exception& error)
    {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
