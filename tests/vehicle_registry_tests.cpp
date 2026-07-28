#include "test_support.hpp"

#include "openmp_plus/vehicle_registry.hpp"

void runVehicleRegistryTests()
{
    using namespace omp_plus;
    using namespace omp_plus::protocol;

    VehicleRegistry registry;
    VehicleState state{.vehicleId = 522,
                       .lifetimeMilliseconds = 0,
                       .speedKph = 210,
                       .healthPercent = 73,
                       .fuelPercent = 18,
                       .flags = static_cast<std::uint16_t>(
                           VehicleFlag::Engine | VehicleFlag::Locked)};
    OMP_REQUIRE(registry.set(7, state));
    const auto stored = registry.get(7);
    OMP_REQUIRE(stored.has_value());
    OMP_REQUIRE(stored->lifetimeMilliseconds ==
                kDefaultVehicleStateLifetimeMilliseconds);
    OMP_REQUIRE(stored->vehicleId == 522);

    state.fuelPercent = 101;
    OMP_REQUIRE(!registry.set(7, state));
    OMP_REQUIRE(registry.get(7)->fuelPercent == 18);

    const auto cleared = registry.clear(7);
    OMP_REQUIRE(cleared.has_value() && *cleared == 522);
    OMP_REQUIRE(!registry.get(7).has_value());
    OMP_REQUIRE(!registry.clear(7).has_value());

    state.fuelPercent = 18;
    OMP_REQUIRE(registry.set(1, state));
    OMP_REQUIRE(registry.set(2, state));
    registry.clearAll();
    OMP_REQUIRE(!registry.get(1).has_value());
    OMP_REQUIRE(!registry.get(2).has_value());
}
