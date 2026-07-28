#include "test_support.hpp"

#include "openmp_plus/session_registry.hpp"

#include <chrono>
#include <cstdint>

void runSessionRegistryTests()
{
    using namespace omp_plus;
    using namespace std::chrono_literals;

    std::uint64_t nextToken = 100;
    SessionRegistry registry([&nextToken]() { return ++nextToken; });
    const SessionRegistry::Clock::time_point start{};

    const SessionRegistry::Session session = registry.begin(7, 0x5, start);
    OMP_REQUIRE(session.id == 101);
    OMP_REQUIRE(session.capabilities == 0x5);
    OMP_REQUIRE(registry.isReady(7));
    OMP_REQUIRE(registry.isReady(7, std::chrono::seconds(10), start + std::chrono::seconds(9)));
    OMP_REQUIRE(!registry.isReady(7, std::chrono::seconds(10), start + std::chrono::seconds(11)));

    OMP_REQUIRE(registry.validate(7, session.id, 1, start + 10ms) ==
                SessionRegistry::Validation::Accepted);
    OMP_REQUIRE(registry.validate(7, session.id, 1, start + 20ms) ==
                SessionRegistry::Validation::Replay);
    OMP_REQUIRE(registry.validate(7, session.id + 1, 2, start + 20ms) ==
                SessionRegistry::Validation::SessionMismatch);
    OMP_REQUIRE(registry.validate(9, session.id, 2, start + 20ms) ==
                SessionRegistry::Validation::UnknownPeer);
    OMP_REQUIRE(registry.nextOutboundSequence(7) == std::uint32_t{1});
    OMP_REQUIRE(registry.nextOutboundSequence(7) == std::uint32_t{2});
    OMP_REQUIRE(!registry.nextOutboundSequence(9).has_value());

    registry.expireOlderThan(1s, start + 2s);
    OMP_REQUIRE(!registry.isReady(7));
}
