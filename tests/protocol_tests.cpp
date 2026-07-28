#include "test_support.hpp"

#include "openmp_plus/protocol.hpp"

#include <cstdint>
#include <stdexcept>
#include <string>
#include <vector>

void runProtocolTests()
{
    using namespace omp_plus;
    using namespace omp_plus::protocol;

    const ClientHello hello{
        .clientVersion = {1, 2, 3},
        .capabilities = static_cast<std::uint64_t>(Capability::Target | Capability::Diagnostics),
        .buildId = "foundation-test"};
    const std::vector<std::uint8_t> helloPayload = encodeClientHello(hello);
    const FrameHeader header{.protocolVersion = kProtocolVersion,
                             .messageType = MessageType::Hello,
                             .flags = 7,
                             .sessionId = 0,
                             .sequence = 0,
                             .requestId = 42};

    const std::vector<std::uint8_t> encoded = encodeFrame(header, helloPayload);
    const DecodeResult decoded = decodeFrame(encoded);
    OMP_REQUIRE(decoded);
    OMP_REQUIRE(decoded.frame.header.messageType == MessageType::Hello);
    OMP_REQUIRE(decoded.frame.header.flags == 7);
    OMP_REQUIRE(decoded.frame.header.requestId == 42);

    ClientHello roundTrip;
    OMP_REQUIRE(decodeClientHello(decoded.frame.payload, roundTrip));
    OMP_REQUIRE(roundTrip.clientVersion == hello.clientVersion);
    OMP_REQUIRE(roundTrip.capabilities == hello.capabilities);
    OMP_REQUIRE(roundTrip.buildId == hello.buildId);

    std::vector<std::uint8_t> badMagic = encoded;
    badMagic[0] = 'X';
    OMP_REQUIRE(decodeFrame(badMagic).error == DecodeError::BadMagic);

    std::vector<std::uint8_t> badSize = encoded;
    badSize.pop_back();
    OMP_REQUIRE(decodeFrame(badSize).error == DecodeError::SizeMismatch);

    ServerWelcome welcome{.serverVersion = {0, 1, 0},
                          .acceptedCapabilities = static_cast<std::uint64_t>(
                              Capability::Target | Capability::Diagnostics),
                          .heartbeatMilliseconds = 2500};
    const std::vector<std::uint8_t> welcomePayload = encodeServerWelcome(welcome);
    ServerWelcome decodedWelcome;
    OMP_REQUIRE(decodeServerWelcome(welcomePayload, decodedWelcome));
    OMP_REQUIRE(decodedWelcome.serverVersion == welcome.serverVersion);
    OMP_REQUIRE(decodedWelcome.acceptedCapabilities == welcome.acceptedCapabilities);
    OMP_REQUIRE(decodedWelcome.heartbeatMilliseconds == 2500);

    const TargetContext target{.contextId = 999,
                               .targetId = 42,
                               .lifetimeMilliseconds = 1200,
                               .flags = static_cast<std::uint16_t>(TargetFlag::DirectSelect),
                               .title = "Demo Vehicle",
                               .options = {{.id = 1, .enabled = true, .label = "Enter"},
                                           {.id = 2, .enabled = false, .label = "Locked"}}};
    const std::vector<std::uint8_t> targetPayload = encodeTargetContext(target);
    TargetContext decodedTarget;
    OMP_REQUIRE(decodeTargetContext(targetPayload, decodedTarget));
    OMP_REQUIRE(decodedTarget == target);

    std::vector<std::uint8_t> truncatedTarget = targetPayload;
    truncatedTarget.pop_back();
    OMP_REQUIRE(!decodeTargetContext(truncatedTarget, decodedTarget));

    std::uint64_t clearContextId{};
    OMP_REQUIRE(decodeTargetClear(encodeTargetClear(999), clearContextId));
    OMP_REQUIRE(clearContextId == 999);

    const TargetMode mode{.contextId = 999, .targetId = 42, .opened = true};
    TargetMode decodedMode;
    OMP_REQUIRE(decodeTargetMode(encodeTargetMode(mode), decodedMode));
    OMP_REQUIRE(decodedMode.contextId == mode.contextId);
    OMP_REQUIRE(decodedMode.targetId == mode.targetId);
    OMP_REQUIRE(decodedMode.opened == mode.opened);

    const TargetSelection selection{.contextId = 999, .targetId = 42, .optionId = 1};
    TargetSelection decodedSelection;
    OMP_REQUIRE(decodeTargetSelection(encodeTargetSelection(selection), decodedSelection));
    OMP_REQUIRE(decodedSelection.contextId == selection.contextId);
    OMP_REQUIRE(decodedSelection.targetId == selection.targetId);
    OMP_REQUIRE(decodedSelection.optionId == selection.optionId);

    const UiDocumentOpen document{
        .documentSessionId = 7001,
        .documentId = 300,
        .lifetimeMilliseconds = 45000,
        .title = "Storage",
        .slots = {{.id = 10, .enabled = true, .label = "Backpack", .value = "Water x2"},
                  {.id = 11, .enabled = false, .label = "Locked", .value = "Rifle"}},
        .actions = {
            {.id = 20, .slotId = 10, .flags = 0, .enabled = true, .label = "Take"},
            {.id = 21,
             .slotId = 0,
             .flags = static_cast<std::uint16_t>(UiActionFlag::CloseOnSuccess),
             .enabled = true,
             .label = "Close"}}};
    const std::vector<std::uint8_t> documentPayload = encodeUiDocumentOpen(document);
    UiDocumentOpen decodedDocument;
    OMP_REQUIRE(decodeUiDocumentOpen(documentPayload, decodedDocument));
    OMP_REQUIRE(decodedDocument == document);

    // Every strict prefix and every trailing-byte variant is malformed. This
    // exercises each reader boundary without relying on a single hand-picked truncation.
    for (std::size_t size = 0; size < documentPayload.size(); ++size)
    {
        const std::vector<std::uint8_t> prefix(documentPayload.begin(),
                                               documentPayload.begin() + size);
        OMP_REQUIRE(!decodeUiDocumentOpen(prefix, decodedDocument));
    }
    std::vector<std::uint8_t> documentWithTrailingByte = documentPayload;
    documentWithTrailingByte.push_back(0xA5);
    OMP_REQUIRE(!decodeUiDocumentOpen(documentWithTrailingByte, decodedDocument));

    std::uint64_t closedDocumentSession{};
    OMP_REQUIRE(
        decodeUiDocumentClose(encodeUiDocumentClose(7001), closedDocumentSession));
    OMP_REQUIRE(closedDocumentSession == 7001);

    const UiDocumentActionRequest actionRequest{.documentSessionId = 7001,
                                                .documentId = 300,
                                                .actionId = 20,
                                                .slotId = 10,
                                                .payload = {}};
    const std::vector<std::uint8_t> actionPayload = encodeUiDocumentAction(actionRequest);
    UiDocumentActionRequest decodedAction;
    OMP_REQUIRE(decodeUiDocumentAction(actionPayload, decodedAction));
    OMP_REQUIRE(decodedAction == actionRequest);
    for (std::size_t size = 0; size < actionPayload.size(); ++size)
    {
        const std::vector<std::uint8_t> prefix(actionPayload.begin(),
                                               actionPayload.begin() + size);
        OMP_REQUIRE(!decodeUiDocumentAction(prefix, decodedAction));
    }

    std::vector<std::uint8_t> forgedLength = actionPayload;
    forgedLength.back() = 64;
    OMP_REQUIRE(!decodeUiDocumentAction(forgedLength, decodedAction));

    bool oversizedPayloadRejected{};
    try
    {
        UiDocumentActionRequest oversized = actionRequest;
        oversized.payload =
            std::string(kMaximumUiActionPayloadBytes + 1, 'X');
        static_cast<void>(encodeUiDocumentAction(oversized));
    }
    catch (const std::invalid_argument&)
    {
        oversizedPayloadRejected = true;
    }
    OMP_REQUIRE(oversizedPayloadRejected);

    std::vector<std::uint8_t> embeddedNullPayload = actionPayload;
    embeddedNullPayload.back() = 1;
    embeddedNullPayload.push_back(0);
    OMP_REQUIRE(!decodeUiDocumentAction(embeddedNullPayload, decodedAction));

    const VehicleState vehicleState{
        .vehicleId = 411,
        .lifetimeMilliseconds = 2500,
        .speedKph = 176,
        .healthPercent = 81,
        .fuelPercent = 39,
        .flags = static_cast<std::uint16_t>(VehicleFlag::Engine | VehicleFlag::Lights)};
    const std::vector<std::uint8_t> vehiclePayload = encodeVehicleState(vehicleState);
    VehicleState decodedVehicle;
    OMP_REQUIRE(decodeVehicleState(vehiclePayload, decodedVehicle));
    OMP_REQUIRE(decodedVehicle == vehicleState);
    for (std::size_t size = 0; size < vehiclePayload.size(); ++size)
    {
        const std::vector<std::uint8_t> prefix(vehiclePayload.begin(),
                                               vehiclePayload.begin() + size);
        OMP_REQUIRE(!decodeVehicleState(prefix, decodedVehicle));
    }
    std::vector<std::uint8_t> trailingVehicle = vehiclePayload;
    trailingVehicle.push_back(0);
    OMP_REQUIRE(!decodeVehicleState(trailingVehicle, decodedVehicle));

    std::uint32_t clearedVehicle{};
    OMP_REQUIRE(decodeVehicleClear(encodeVehicleClear(411), clearedVehicle));
    OMP_REQUIRE(clearedVehicle == 411);
}
