#include "test_support.hpp"

#include "openmp_plus/ui_scaling.hpp"

#include <cmath>

namespace
{
bool approximately(float left, float right)
{
    return std::fabs(left - right) < 0.001F;
}
} // namespace

void runUiScalingTests()
{
    using namespace omp_plus;

    const UiViewportLayout invalid = calculateUiViewportLayout({});
    OMP_REQUIRE(approximately(invalid.densityIndependentPixelRatio, 1.0F));
    OMP_REQUIRE(invalid.safeLeft == 0);
    OMP_REQUIRE(invalid.safeTop == 0);

    const UiViewportLayout fullHd =
        calculateUiViewportLayout({.backBufferWidth = 1920,
                                   .backBufferHeight = 1080,
                                   .clientWidth = 1920,
                                   .clientHeight = 1080,
                                   .windowDpi = 96});
    OMP_REQUIRE(approximately(fullHd.densityIndependentPixelRatio, 1.0F));
    OMP_REQUIRE(fullHd.safeLeft == 27);
    OMP_REQUIRE(fullHd.safeTop == 27);
    OMP_REQUIRE(fullHd.safeRight == fullHd.safeLeft);
    OMP_REQUIRE(fullHd.safeBottom == fullHd.safeTop);

    const UiViewportLayout highDpi =
        calculateUiViewportLayout({.backBufferWidth = 3840,
                                   .backBufferHeight = 2160,
                                   .clientWidth = 3840,
                                   .clientHeight = 2160,
                                   .windowDpi = 192});
    OMP_REQUIRE(approximately(highDpi.densityIndependentPixelRatio, 2.0F));
    OMP_REQUIRE(highDpi.safeLeft == 54);
    OMP_REQUIRE(highDpi.safeTop == 54);

    const UiViewportLayout virtualized =
        calculateUiViewportLayout({.backBufferWidth = 1920,
                                   .backBufferHeight = 1080,
                                   .clientWidth = 1280,
                                   .clientHeight = 720,
                                   .windowDpi = 96});
    OMP_REQUIRE(approximately(virtualized.densityIndependentPixelRatio, 1.5F));

    const UiViewportLayout ultraWide =
        calculateUiViewportLayout({.backBufferWidth = 2560,
                                   .backBufferHeight = 1080,
                                   .clientWidth = 2560,
                                   .clientHeight = 1080,
                                   .windowDpi = 96});
    OMP_REQUIRE(ultraWide.safeLeft == 347);
    OMP_REQUIRE(ultraWide.safeTop == 27);

    const UiViewportLayout extremeWide =
        calculateUiViewportLayout({.backBufferWidth = 5120,
                                   .backBufferHeight = 1440,
                                   .clientWidth = 5120,
                                   .clientHeight = 1440,
                                   .windowDpi = 96});
    OMP_REQUIRE(extremeWide.safeLeft <= 1127);
    OMP_REQUIRE(extremeWide.safeLeft * 2 < 5120);

    const UiViewportLayout clampedDensity =
        calculateUiViewportLayout({.backBufferWidth = 3840,
                                   .backBufferHeight = 2160,
                                   .clientWidth = 960,
                                   .clientHeight = 540,
                                   .windowDpi = 384});
    OMP_REQUIRE(approximately(clampedDensity.densityIndependentPixelRatio, 2.5F));
}
