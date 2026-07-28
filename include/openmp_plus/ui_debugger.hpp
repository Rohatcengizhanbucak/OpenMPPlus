#pragma once

#include <string_view>

namespace omp_plus
{
struct UiDebuggerState
{
    bool toggleKeyDown{};
    bool visible{};
};

struct UiDebuggerUpdate
{
    bool visible{};
    bool visibilityChanged{};
};

[[nodiscard]] bool isUiDebuggerRequested(std::string_view value) noexcept;

[[nodiscard]] UiDebuggerUpdate updateUiDebugger(UiDebuggerState& state,
                                                bool available,
                                                bool passiveUiVisible,
                                                bool toggleKeyDown) noexcept;
} // namespace omp_plus
