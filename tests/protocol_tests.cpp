#include "test_support.hpp"

#include "openmp_plus/protocol.hpp"

#include <cstdint>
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
}
