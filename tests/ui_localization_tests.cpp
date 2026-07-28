#include "test_support.hpp"

#include "openmp_plus/ui_localization.hpp"

void runUiLocalizationTests()
{
    using namespace omp_plus;

    OMP_REQUIRE(selectUiLocale("", "tr-TR") == UiLocale::Turkish);
    OMP_REQUIRE(selectUiLocale("", "tr_TR.UTF-8") == UiLocale::Turkish);
    OMP_REQUIRE(selectUiLocale("", "EN-us") == UiLocale::English);
    OMP_REQUIRE(selectUiLocale("tr", "en-US") == UiLocale::Turkish);
    OMP_REQUIRE(selectUiLocale("en", "tr-TR") == UiLocale::English);
    OMP_REQUIRE(selectUiLocale("unsupported", "tr-TR") == UiLocale::Turkish);
    OMP_REQUIRE(selectUiLocale("unsupported", "de-DE") == UiLocale::English);

    const UiTextCatalog english = uiTextCatalog(UiLocale::English);
    OMP_REQUIRE(english.localeTag == "en");
    OMP_REQUIRE(english.runtimeReady == "Data model online");
    OMP_REQUIRE(english.targetModifierKey == "ALT");
    OMP_REQUIRE(english.targetCloseHint == "ESC or right click to close");

    const UiTextCatalog turkish = uiTextCatalog(UiLocale::Turkish);
    OMP_REQUIRE(turkish.localeTag == "tr");
    OMP_REQUIRE(turkish.runtimeReady == "Veri modeli hazır");
    OMP_REQUIRE(turkish.targetModifierKey == "ALT");
    OMP_REQUIRE(turkish.targetCloseHint == "Kapatmak için ESC veya sağ tık");
}
