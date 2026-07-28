#include "test_support.hpp"

#include "openmp_plus/target_registry.hpp"

#include <chrono>
#include <cstdint>

void runTargetRegistryTests()
{
    using namespace std::chrono_literals;
    using namespace omp_plus;

    std::uint64_t token = 100;
    TargetRegistry registry([&token]() { return ++token; });
    const TargetRegistry::Clock::time_point start{};

    OMP_REQUIRE(!registry.begin(-1, 10, "Target", 1000, 0, start));
    OMP_REQUIRE(registry.begin(7, 10, "Vehicle", 1000, 0, start));
    OMP_REQUIRE(registry.validateContext(7, 101, 10, start) ==
                TargetRegistry::Validation::NotPublished);
    OMP_REQUIRE(registry.addOption(7, 10, {.id = 1, .enabled = true, .label = "Enter"}));
    OMP_REQUIRE(registry.addOption(7, 10, {.id = 2, .enabled = false, .label = "Locked"}));
    OMP_REQUIRE(!registry.addOption(7, 10, {.id = 1, .enabled = true, .label = "Duplicate"}));

    const auto published = registry.publish(7, 10, start);
    OMP_REQUIRE(published.has_value());
    OMP_REQUIRE(published->contextId == 101);
    OMP_REQUIRE(published->options.size() == 2);
    OMP_REQUIRE(!registry.addOption(7, 10, {.id = 3, .enabled = true, .label = "Late"}));

    OMP_REQUIRE(
        registry.select(7, {.contextId = 999, .targetId = 10, .optionId = 1}, start).validation ==
        TargetRegistry::Validation::ContextMismatch);
    OMP_REQUIRE(
        registry.select(7, {.contextId = 101, .targetId = 11, .optionId = 1}, start).validation ==
        TargetRegistry::Validation::TargetMismatch);
    OMP_REQUIRE(
        registry.select(7, {.contextId = 101, .targetId = 10, .optionId = 99}, start).validation ==
        TargetRegistry::Validation::UnknownOption);
    OMP_REQUIRE(
        registry.select(7, {.contextId = 101, .targetId = 10, .optionId = 2}, start).validation ==
        TargetRegistry::Validation::DisabledOption);
    OMP_REQUIRE(
        registry.select(7, {.contextId = 101, .targetId = 10, .optionId = 1}, start + 1001ms)
            .validation == TargetRegistry::Validation::Expired);

    OMP_REQUIRE(registry.begin(7, 10, "Vehicle", 5000, 0, start));
    OMP_REQUIRE(registry.addOption(7, 10, {.id = 1, .enabled = true, .label = "Enter"}));
    const auto refreshed = registry.publish(7, 10, start);
    OMP_REQUIRE(refreshed.has_value());
    OMP_REQUIRE(refreshed->contextId == 102);
    OMP_REQUIRE(
        registry.select(7, {.contextId = 101, .targetId = 10, .optionId = 1}, start).validation ==
        TargetRegistry::Validation::ContextMismatch);
    OMP_REQUIRE(
        registry.select(7, {.contextId = 102, .targetId = 10, .optionId = 1}, start).validation ==
        TargetRegistry::Validation::Accepted);
    OMP_REQUIRE(!registry.get(7).has_value());

    OMP_REQUIRE(registry.begin(7, 11, "Long target", 60000, 0, start));
    const auto bounded = registry.get(7);
    OMP_REQUIRE(bounded.has_value());
    OMP_REQUIRE(bounded->lifetimeMilliseconds ==
                protocol::kMaximumTargetLifetimeMilliseconds);
}
