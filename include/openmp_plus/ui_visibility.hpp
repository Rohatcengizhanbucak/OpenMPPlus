#pragma once

namespace omp_plus
{
struct UiVisibilityInput
{
    bool transportReady{};
    bool gameStateReadable{};
    bool worldReady{};
    bool hudVisible{};
    bool mainMenu{};
    bool paused{};
    bool frontEndMenu{};
};

[[nodiscard]] constexpr bool shouldRenderPassiveUi(const UiVisibilityInput& input)
{
    return input.transportReady && input.gameStateReadable && input.worldReady &&
           input.hudVisible && !input.mainMenu && !input.paused && !input.frontEndMenu;
}
} // namespace omp_plus
