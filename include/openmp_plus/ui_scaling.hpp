#pragma once

#include <cstdint>

namespace omp_plus
{
struct UiViewportInput
{
    std::uint32_t backBufferWidth{};
    std::uint32_t backBufferHeight{};
    std::uint32_t clientWidth{};
    std::uint32_t clientHeight{};
    std::uint32_t windowDpi{96};
};

struct UiViewportLayout
{
    float densityIndependentPixelRatio{1.0F};
    std::uint32_t safeLeft{};
    std::uint32_t safeTop{};
    std::uint32_t safeRight{};
    std::uint32_t safeBottom{};

    friend constexpr bool operator==(const UiViewportLayout&,
                                     const UiViewportLayout&) = default;
};

[[nodiscard]] UiViewportLayout calculateUiViewportLayout(const UiViewportInput& input) noexcept;
} // namespace omp_plus
