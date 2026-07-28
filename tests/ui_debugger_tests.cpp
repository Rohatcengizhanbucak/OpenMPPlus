#include "test_support.hpp"

#include "openmp_plus/ui_debugger.hpp"

void runUiDebuggerTests()
{
    using namespace omp_plus;

    OMP_REQUIRE(isUiDebuggerRequested("1"));
    OMP_REQUIRE(isUiDebuggerRequested("true"));
    OMP_REQUIRE(isUiDebuggerRequested(" YES "));
    OMP_REQUIRE(isUiDebuggerRequested("On"));
    OMP_REQUIRE(!isUiDebuggerRequested(""));
    OMP_REQUIRE(!isUiDebuggerRequested("0"));
    OMP_REQUIRE(!isUiDebuggerRequested("false"));
    OMP_REQUIRE(!isUiDebuggerRequested("debug"));

    UiDebuggerState state;
    UiDebuggerUpdate update = updateUiDebugger(state, true, true, false);
    OMP_REQUIRE(!update.visible);
    OMP_REQUIRE(!update.visibilityChanged);

    update = updateUiDebugger(state, true, true, true);
    OMP_REQUIRE(update.visible);
    OMP_REQUIRE(update.visibilityChanged);

    update = updateUiDebugger(state, true, true, true);
    OMP_REQUIRE(update.visible);
    OMP_REQUIRE(!update.visibilityChanged);

    update = updateUiDebugger(state, true, false, true);
    OMP_REQUIRE(!update.visible);
    OMP_REQUIRE(update.visibilityChanged);

    update = updateUiDebugger(state, true, true, true);
    OMP_REQUIRE(!update.visible);
    OMP_REQUIRE(!update.visibilityChanged);

    static_cast<void>(updateUiDebugger(state, true, true, false));
    update = updateUiDebugger(state, true, true, true);
    OMP_REQUIRE(update.visible);
    OMP_REQUIRE(update.visibilityChanged);

    update = updateUiDebugger(state, false, true, false);
    OMP_REQUIRE(!update.visible);
    OMP_REQUIRE(update.visibilityChanged);
}
