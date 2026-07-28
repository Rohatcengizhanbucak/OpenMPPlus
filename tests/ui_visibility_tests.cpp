#include "test_support.hpp"

#include "openmp_plus/ui_visibility.hpp"

void runUiVisibilityTests()
{
    using namespace omp_plus;

    UiVisibilityInput input{.transportReady = true,
                            .gameStateReadable = true,
                            .worldReady = true,
                            .hudVisible = true};
    OMP_REQUIRE(shouldRenderPassiveUi(input));

    input.transportReady = false;
    OMP_REQUIRE(!shouldRenderPassiveUi(input));
    input.transportReady = true;

    input.gameStateReadable = false;
    OMP_REQUIRE(!shouldRenderPassiveUi(input));
    input.gameStateReadable = true;

    input.worldReady = false;
    OMP_REQUIRE(!shouldRenderPassiveUi(input));
    input.worldReady = true;

    input.hudVisible = false;
    OMP_REQUIRE(!shouldRenderPassiveUi(input));
    input.hudVisible = true;

    input.mainMenu = true;
    OMP_REQUIRE(!shouldRenderPassiveUi(input));
    input.mainMenu = false;

    input.paused = true;
    OMP_REQUIRE(!shouldRenderPassiveUi(input));
    input.paused = false;

    input.frontEndMenu = true;
    OMP_REQUIRE(!shouldRenderPassiveUi(input));
}
