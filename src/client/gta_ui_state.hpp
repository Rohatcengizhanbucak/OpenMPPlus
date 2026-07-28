#pragma once

namespace omp_plus::client
{
struct GtaUiState
{
    bool readable{};
    bool worldReady{};
    bool hudVisible{};
    bool mainMenu{};
    bool paused{};
    bool frontEndMenu{};
};

[[nodiscard]] GtaUiState readGtaUiState();
} // namespace omp_plus::client
