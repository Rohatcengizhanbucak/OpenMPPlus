#include "openmp_plus/ui_localization.hpp"

#include <cctype>
#include <optional>

namespace omp_plus
{
namespace
{
std::optional<UiLocale> parseLocale(std::string_view tag) noexcept
{
    while (!tag.empty() && std::isspace(static_cast<unsigned char>(tag.front())) != 0)
        tag.remove_prefix(1);

    std::size_t languageLength = 0;
    while (languageLength < tag.size())
    {
        const unsigned char character = static_cast<unsigned char>(tag[languageLength]);
        if (character == '-' || character == '_' || character == '.' || character == '@' ||
            std::isspace(character) != 0)
        {
            break;
        }
        ++languageLength;
    }

    if (languageLength != 2)
        return std::nullopt;

    const char first =
        static_cast<char>(std::tolower(static_cast<unsigned char>(tag[0])));
    const char second =
        static_cast<char>(std::tolower(static_cast<unsigned char>(tag[1])));
    if (first == 'e' && second == 'n')
        return UiLocale::English;
    if (first == 't' && second == 'r')
        return UiLocale::Turkish;
    return std::nullopt;
}
} // namespace

UiLocale selectUiLocale(std::string_view preferred, std::string_view systemLocale) noexcept
{
    if (const std::optional<UiLocale> locale = parseLocale(preferred))
        return *locale;
    if (const std::optional<UiLocale> locale = parseLocale(systemLocale))
        return *locale;
    return UiLocale::English;
}

UiTextCatalog uiTextCatalog(UiLocale locale) noexcept
{
    if (locale == UiLocale::Turkish)
    {
        return {.localeTag = "tr",
                .runtimeReady = "Veri modeli hazır",
                .targetModifierKey = "ALT",
                .targetCloseHint = "Kapatmak için ESC veya sağ tık"};
    }

    return {.localeTag = "en",
            .runtimeReady = "Data model online",
            .targetModifierKey = "ALT",
            .targetCloseHint = "ESC or right click to close"};
}
} // namespace omp_plus
