#include "test_support.hpp"

#include "openmp_plus/vehicle_controller.hpp"

#include <chrono>

void runVehicleControllerTests()
{
    using namespace omp_plus;
    using namespace omp_plus::protocol;
    using namespace std::chrono_literals;

    const auto start = VehicleController::Clock::time_point{} + 1s;
    VehicleController controller;
    const VehicleState state{
        .vehicleId = 411,
        .lifetimeMilliseconds = 2000,
        .speedKph = 134,
        .healthPercent = 87,
        .fuelPercent = 42,
        .flags = static_cast<std::uint16_t>(VehicleFlag::Engine | VehicleFlag::Lights)};
    OMP_REQUIRE(controller.apply(state, start));

    const VehicleController::Snapshot active = controller.snapshot(start + 500ms);
    OMP_REQUIRE(active.active);
    OMP_REQUIRE(active.vehicleId == 411);
    OMP_REQUIRE(active.speedKph == 134);
    OMP_REQUIRE(active.healthPercent == 87);
    OMP_REQUIRE(active.fuelPercent == 42);
    OMP_REQUIRE(active.engine);
    OMP_REQUIRE(!active.locked);
    OMP_REQUIRE(active.lights);
    OMP_REQUIRE(active.remainingMilliseconds == 1500);

    controller.applyClear(400);
    OMP_REQUIRE(controller.snapshot(start + 600ms).active);
    controller.applyClear(411);
    OMP_REQUIRE(!controller.snapshot(start + 600ms).active);

    OMP_REQUIRE(controller.apply(state, start));
    OMP_REQUIRE(!controller.snapshot(start + 2000ms).active);

    VehicleState invalid = state;
    invalid.healthPercent = 101;
    OMP_REQUIRE(!controller.apply(invalid, start));

    OMP_REQUIRE(controller.apply(state, start));
    controller.applyClear(0);
    OMP_REQUIRE(!controller.snapshot(start).active);
}
