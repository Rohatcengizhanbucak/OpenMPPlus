#include "openmp_plus/ui_debugger.hpp"

#include <cctype>

namespace omp_plus
{
namespace
{
bool equalsIgnoreCase(std::string_view left, std::string_view right) noexcept
{
    if (left.size() != right.size())
        return false;

    for (std::size_t index = 0; index < left.size(); ++index)
    {
        const unsigned char leftCharacter = static_cast<unsigned char>(left[index]);
        const unsigned char rightCharacter = static_cast<unsigned char>(right[index]);
        if (std::tolower(leftCharacter) != std::tolower(rightCharacter))
            return false;
    }
    return true;
}

std::string_view trim(std::string_view value) noexcept
{
    while (!value.empty() && std::isspace(static_cast<unsigned char>(value.front())) != 0)
        value.remove_prefix(1);
    while (!value.empty() && std::isspace(static_cast<unsigned char>(value.back())) != 0)
        value.remove_suffix(1);
    return value;
}
} // namespace

bool isUiDebuggerRequested(std::string_view value) noexcept
{
    value = trim(value);
    return value == "1" || equalsIgnoreCase(value, "true") ||
           equalsIgnoreCase(value, "yes") || equalsIgnoreCase(value, "on");
}

UiDebuggerUpdate updateUiDebugger(UiDebuggerState& state,
                                  bool available,
                                  bool passiveUiVisible,
                                  bool toggleKeyDown) noexcept
{
    const bool previousVisibility = state.visible;
    const bool togglePressed = toggleKeyDown && !state.toggleKeyDown;
    state.toggleKeyDown = toggleKeyDown;

    if (!available || !passiveUiVisible)
        state.visible = false;
    else if (togglePressed)
        state.visible = !state.visible;

    return {.visible = state.visible,
            .visibilityChanged = state.visible != previousVisibility};
}
} // namespace omp_plus
