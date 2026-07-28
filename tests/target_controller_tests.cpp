#include "test_support.hpp"

#include "openmp_plus/target_controller.hpp"

#include <chrono>
#include <vector>

namespace
{
omp_plus::protocol::TargetContext context(std::uint64_t contextId, std::uint16_t flags = 0)
{
    return {.contextId = contextId,
            .targetId = 77,
            .lifetimeMilliseconds = 1000,
            .flags = flags,
            .title = "Vehicle",
            .options = {{.id = 1, .enabled = false, .label = "Locked"},
                        {.id = 2, .enabled = true, .label = "Enter"}}};
}
} // namespace

void runTargetControllerTests()
{
    using namespace std::chrono_literals;
    using namespace omp_plus;
    const TargetController::Clock::time_point start{};

    InputManager directInput;
    TargetController direct(directInput);
    std::vector<protocol::TargetSelection> selections;
    direct.setSelectionSender(
        [&selections](const protocol::TargetSelection& selection,
                      TargetController::Clock::time_point)
        {
            selections.push_back(selection);
            return true;
        });
    OMP_REQUIRE(direct.applyContext(
        context(10, static_cast<std::uint16_t>(protocol::TargetFlag::DirectSelect)), start));
    direct.tick({}, start);
    direct.tick({.alt = true}, start + 1ms);
    OMP_REQUIRE(selections.size() == 1);
    OMP_REQUIRE(selections[0].contextId == 10);
    OMP_REQUIRE(selections[0].optionId == 2);
    OMP_REQUIRE(!direct.snapshot(start + 2ms).active);
    OMP_REQUIRE(directInput.activeLeaseCount() == 0);

    InputManager modalInput;
    TargetController modal(modalInput);
    std::vector<protocol::TargetMode> modes;
    modal.setModeSender(
        [&modes](const protocol::TargetMode& mode, TargetController::Clock::time_point)
        {
            modes.push_back(mode);
            return true;
        });
    OMP_REQUIRE(modal.applyContext(context(20), start));
    OMP_REQUIRE(modal.snapshot(start).promptVisible);
    OMP_REQUIRE(!modalInput.snapshot(start).blocksGameControls);
    modal.tick({}, start);
    modal.tick({.alt = true}, start + 1ms);
    OMP_REQUIRE(modal.snapshot(start + 2ms).menuOpen);
    OMP_REQUIRE(modalInput.snapshot(start + 2ms).blocksGameControls);
    modal.tick({}, start + 3ms);
    OMP_REQUIRE(modal.snapshot(start + 4ms).menuOpen);
    OMP_REQUIRE(modalInput.snapshot(start + 4ms).blocksGameControls);
    OMP_REQUIRE(modalInput.activeLeaseCount() == 1);
    OMP_REQUIRE(modes.size() == 1);
    OMP_REQUIRE(modes[0].opened);
    modal.tick({.rightMouse = true}, start + 5ms);
    OMP_REQUIRE(!modal.snapshot(start + 6ms).active);
    OMP_REQUIRE(!modalInput.snapshot(start + 6ms).blocksGameControls);
    OMP_REQUIRE(modalInput.activeLeaseCount() == 0);
    OMP_REQUIRE(modes.size() == 2);
    OMP_REQUIRE(!modes[1].opened);

    OMP_REQUIRE(modal.applyContext(context(30), start + 10ms));
    modal.tick({}, start + 10ms);
    modal.tick({.alt = true}, start + 11ms);
    modal.tick({.focused = false}, start + 12ms);
    const TargetController::Snapshot unfocused = modal.snapshot(start + 13ms);
    OMP_REQUIRE(unfocused.active);
    OMP_REQUIRE(!unfocused.menuOpen);
    OMP_REQUIRE(modalInput.activeLeaseCount() == 0);
    modal.applyClear(999);
    OMP_REQUIRE(modal.snapshot(start + 14ms).active);
    modal.applyClear(30);
    OMP_REQUIRE(!modal.snapshot(start + 15ms).active);

    OMP_REQUIRE(modal.applyContext(context(40), start + 20ms));
    OMP_REQUIRE(!modal.snapshot(start + 1020ms).active);
    OMP_REQUIRE(modalInput.activeLeaseCount() == 0);

    OMP_REQUIRE(modal.applyContext(context(50), start + 2s));
    modal.tick({}, start + 2s);
    modal.tick({.alt = true}, start + 2001ms);
    modal.tick({.textInput = true}, start + 2002ms);
    OMP_REQUIRE(modal.snapshot(start + 2003ms).active);
    OMP_REQUIRE(!modal.snapshot(start + 2003ms).menuOpen);
    OMP_REQUIRE(modalInput.activeLeaseCount() == 0);

    modal.tick({}, start + 2004ms);
    modal.tick({.alt = true}, start + 2005ms);
    OMP_REQUIRE(modal.snapshot(start + 2006ms).menuOpen);
    modal.tick({.escape = true}, start + 2007ms);
    OMP_REQUIRE(!modal.snapshot(start + 2008ms).active);
    OMP_REQUIRE(modalInput.activeLeaseCount() == 0);

    std::vector<protocol::TargetSelection> modalSelections;
    modal.setSelectionSender(
        [&modalSelections](const protocol::TargetSelection& selection,
                           TargetController::Clock::time_point)
        {
            modalSelections.push_back(selection);
            return true;
        });
    OMP_REQUIRE(modal.applyContext(context(60), start + 3s));
    modal.tick({}, start + 3s);
    modal.tick({.alt = true}, start + 3001ms);
    OMP_REQUIRE(modal.snapshot(start + 3002ms).menuOpen);
    OMP_REQUIRE(!modal.select(1, start + 3003ms));
    OMP_REQUIRE(modal.select(2, start + 3004ms));
    OMP_REQUIRE(modalSelections.size() == 1);
    OMP_REQUIRE(modalSelections[0].contextId == 60);
    OMP_REQUIRE(modalSelections[0].targetId == 77);
    OMP_REQUIRE(modalSelections[0].optionId == 2);
    OMP_REQUIRE(!modal.snapshot(start + 3005ms).active);
    OMP_REQUIRE(modalInput.activeLeaseCount() == 0);
}
