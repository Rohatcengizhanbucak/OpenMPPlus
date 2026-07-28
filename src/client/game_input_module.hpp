#pragma once

#include "openmp_plus/runtime.hpp"

#include <Windows.h>

#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <string_view>

namespace omp_plus::client
{
class TransportModule;
class RmlUiRuntime;

class GameInputModule final : public Module
{
  public:
    GameInputModule(TransportModule& transport, RmlUiRuntime& rmlUi);
    ~GameInputModule() override;

    [[nodiscard]] std::string_view name() const override;
    [[nodiscard]] bool start() override;
    void stop() noexcept override;

  private:
    using UpdatePadsFunction = void(__cdecl*)();
    using SetCursorPosFunction = BOOL(WINAPI*)(int, int);

    [[nodiscard]] bool supportsExecutable() const;
    [[nodiscard]] bool diskImageHasUpdatePadsSignature() const;
    [[nodiscard]] bool installPadHook();
    void uninstallPadHook() noexcept;
    [[nodiscard]] bool installCursorHook();
    void uninstallCursorHook() noexcept;
    void afterPadUpdate() noexcept;
    void clearInputFrame() noexcept;
    [[nodiscard]] bool modalButtonsReleased() const noexcept;
    [[nodiscard]] bool shouldBlockGameInput() const noexcept;

    static void __cdecl hookUpdatePads();
    static BOOL WINAPI hookSetCursorPos(int x, int y);

    static constexpr std::uintptr_t kUpdatePadsRva = 0x141DD0;
    static constexpr std::size_t kUpdatePadsPatchSize = 10;
    static constexpr std::size_t kOriginalUpdatePadsPatchSize = 7;
    static constexpr unsigned kTransitionFlushFrames = 4;

    TransportModule& transport_;
    RmlUiRuntime& rmlUi_;
    HMODULE executable_{};
    std::byte* updatePadsAddress_{};
    std::array<std::byte, kUpdatePadsPatchSize> originalUpdatePadsBytes_{};
    std::array<std::byte, kUpdatePadsPatchSize> patchedUpdatePadsBytes_{};
    std::size_t installedUpdatePadsPatchSize_{};
    UpdatePadsFunction originalUpdatePads_{};
    void* updatePadsTrampoline_{};
    SetCursorPosFunction* cursorIatSlot_{};
    SetCursorPosFunction originalSetCursorPos_{};
    bool padHookInstalled_{};
    bool cursorHookInstalled_{};
    bool inputBlockWasActive_{};
    bool waitForModalButtonRelease_{};
    unsigned transitionFlushFrames_{};
    std::atomic_bool active_{false};

    static std::atomic<GameInputModule*> activeInstance_;
};
} // namespace omp_plus::client
