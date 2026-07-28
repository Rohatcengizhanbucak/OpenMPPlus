#include "test_support.hpp"

#include "openmp_plus/input_manager.hpp"

#include <chrono>

void runInputManagerTests()
{
    using namespace omp_plus;
    using namespace std::chrono_literals;

    InputManager input;
    const InputManager::Clock::time_point start{};

    const auto passive = input.acquire({.owner = "vehicle_hud",
                                        .mode = InputMode::Passive,
                                        .resources = InputResource::Keyboard,
                                        .priority = 1,
                                        .lifetime = 1s},
                                       start);
    OMP_REQUIRE(passive.has_value());
    OMP_REQUIRE(!input.snapshot(start).blocksGameControls);

    const auto modal = input.acquire(
        {.owner = "target_menu",
         .mode = InputMode::Modal,
         .resources = InputResource::Keyboard | InputResource::Mouse | InputResource::GameControls,
         .priority = 10,
         .lifetime = 650ms},
        start);
    OMP_REQUIRE(modal.has_value());

    const InputManager::Snapshot active = input.snapshot(start + 1ms);
    OMP_REQUIRE(active.blocksGameControls);
    OMP_REQUIRE(active.keyboardOwner == "target_menu");
    OMP_REQUIRE(active.gameControlsOwner == "target_menu");

    const InputManager::Snapshot expired = input.snapshot(start + 700ms);
    OMP_REQUIRE(!expired.blocksGameControls);
    OMP_REQUIRE(expired.keyboardOwner == "vehicle_hud");

    OMP_REQUIRE(input.release(*passive));
    OMP_REQUIRE(input.activeLeaseCount() == 0);
}
