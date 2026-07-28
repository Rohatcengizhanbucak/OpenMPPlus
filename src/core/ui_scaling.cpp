#include "openmp_plus/ui_scaling.hpp"

#include <algorithm>
#include <cmath>

namespace omp_plus
{
namespace
{
constexpr float kDefaultDpi = 96.0F;
constexpr float kMinimumDensityRatio = 1.0F;
constexpr float kMaximumDensityRatio = 2.5F;
constexpr float kDesignAspectRatio = 16.0F / 9.0F;

std::uint32_t rounded(float value)
{
    return static_cast<std::uint32_t>(std::lround(std::max(value, 0.0F)));
}
} // namespace

UiViewportLayout calculateUiViewportLayout(const UiViewportInput& input) noexcept
{
    if (input.backBufferWidth == 0 || input.backBufferHeight == 0)
        return {};

    const float dpiRatio =
        input.windowDpi > 0 ? static_cast<float>(input.windowDpi) / kDefaultDpi : 1.0F;
    float clientToBackBufferRatio = 1.0F;
    if (input.clientWidth > 0 && input.clientHeight > 0)
    {
        const float horizontalRatio =
            static_cast<float>(input.backBufferWidth) / static_cast<float>(input.clientWidth);
        const float verticalRatio =
            static_cast<float>(input.backBufferHeight) / static_cast<float>(input.clientHeight);
        clientToBackBufferRatio = std::min(horizontalRatio, verticalRatio);
    }

    const float densityRatio =
        std::clamp(std::max(dpiRatio, clientToBackBufferRatio), kMinimumDensityRatio,
                   kMaximumDensityRatio);

    const float shortEdge =
        static_cast<float>(std::min(input.backBufferWidth, input.backBufferHeight));
    const float baseInset =
        std::clamp(shortEdge * 0.025F, 12.0F * densityRatio, 48.0F * densityRatio);

    const float designWidth = static_cast<float>(input.backBufferHeight) * kDesignAspectRatio;
    const float aspectInset =
        std::max((static_cast<float>(input.backBufferWidth) - designWidth) * 0.5F, 0.0F);
    const float maximumHorizontalInset = static_cast<float>(input.backBufferWidth) * 0.22F;
    const float maximumVerticalInset = static_cast<float>(input.backBufferHeight) * 0.12F;

    const std::uint32_t horizontalInset =
        rounded(std::min(baseInset + aspectInset, maximumHorizontalInset));
    const std::uint32_t verticalInset =
        rounded(std::min(baseInset, maximumVerticalInset));

    return {.densityIndependentPixelRatio = densityRatio,
            .safeLeft = horizontalInset,
            .safeTop = verticalInset,
            .safeRight = horizontalInset,
            .safeBottom = verticalInset};
}
} // namespace omp_plus
