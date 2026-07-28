#include "test_support.hpp"

#include "openmp_plus/target_ui_model.hpp"

void runTargetUiModelTests()
{
    using namespace omp_plus;

    const TargetUiModel empty = makeTargetUiModel({});
    OMP_REQUIRE(!empty.active);
    OMP_REQUIRE(empty.options.empty());

    const TargetController::Snapshot snapshot{
        .active = true,
        .menuOpen = false,
        .promptVisible = true,
        .contextId = 991,
        .targetId = 42,
        .title = "Vehicle",
        .options = {{.id = 1, .enabled = false, .label = "Locked"},
                    {.id = 2, .enabled = true, .label = "Enter"}},
    };
    const TargetUiModel model = makeTargetUiModel(snapshot);
    OMP_REQUIRE(model.active);
    OMP_REQUIRE(!model.menuOpen);
    OMP_REQUIRE(model.promptVisible);
    OMP_REQUIRE(model.contextId == 991);
    OMP_REQUIRE(model.targetId == 42);
    OMP_REQUIRE(model.title == "Vehicle");
    OMP_REQUIRE(model.primaryAction == "Enter");
    OMP_REQUIRE(model.options.size() == 2);
    OMP_REQUIRE(model.options[0].id == 1);
    OMP_REQUIRE(!model.options[0].enabled);
    OMP_REQUIRE(model.options[1].enabled);
    OMP_REQUIRE(model.options[1].label == "Enter");

    TargetController::Snapshot unavailable = snapshot;
    unavailable.options[1].enabled = false;
    OMP_REQUIRE(makeTargetUiModel(unavailable).primaryAction.empty());

    TargetController::Snapshot menu = snapshot;
    menu.menuOpen = true;
    const TargetUiSelection valid{
        .contextId = menu.contextId, .targetId = menu.targetId, .optionId = 2};
    OMP_REQUIRE(isTargetUiSelectionAllowed(menu, valid));

    TargetUiSelection invalid = valid;
    invalid.contextId++;
    OMP_REQUIRE(!isTargetUiSelectionAllowed(menu, invalid));
    invalid = valid;
    invalid.targetId++;
    OMP_REQUIRE(!isTargetUiSelectionAllowed(menu, invalid));
    invalid = valid;
    invalid.optionId = 1;
    OMP_REQUIRE(!isTargetUiSelectionAllowed(menu, invalid));
    invalid.optionId = 999;
    OMP_REQUIRE(!isTargetUiSelectionAllowed(menu, invalid));

    menu.menuOpen = false;
    OMP_REQUIRE(!isTargetUiSelectionAllowed(menu, valid));
    menu.menuOpen = true;
    menu.active = false;
    OMP_REQUIRE(!isTargetUiSelectionAllowed(menu, valid));
}
