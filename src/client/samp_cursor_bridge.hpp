#pragma once

#include <Windows.h>

#include <cstdint>

namespace omp_plus::client
{
class SampCursorBridge
{
  public:
    using SetCursorModeFunction = void(__thiscall*)(void*, int, BOOL);

    [[nodiscard]] bool acquire();
    void release() noexcept;

    [[nodiscard]] bool ownsCursor() const noexcept;

  private:
    void clearOwnership() noexcept;

    HMODULE module_{};
    void* game_{};
    SetCursorModeFunction setCursorMode_{};
    int previousMode_{};
    bool owned_{};
    bool unsupportedProfileLogged_{};
};
} // namespace omp_plus::client
