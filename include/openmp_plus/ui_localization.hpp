#pragma once

#include <string_view>

namespace omp_plus
{
enum class UiLocale
{
    English,
    Turkish,
};

struct UiTextCatalog
{
    std::string_view localeTag;
    std::string_view runtimeReady;
    std::string_view targetModifierKey;
    std::string_view targetCloseHint;
};

[[nodiscard]] UiLocale selectUiLocale(std::string_view preferred,
                                      std::string_view systemLocale) noexcept;
[[nodiscard]] UiTextCatalog uiTextCatalog(UiLocale locale) noexcept;
} // namespace omp_plus
