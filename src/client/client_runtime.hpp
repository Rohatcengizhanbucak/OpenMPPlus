#pragma once

#include "openmp_plus/input_manager.hpp"
#include "openmp_plus/runtime.hpp"

#include <Windows.h>

#include <atomic>
#include <mutex>

namespace omp_plus::client
{
class D3D9RenderBackend;
class CrashDiagnostics;
class GameInputModule;
class RmlUiRuntime;
class TransportModule;
} // namespace omp_plus::client

namespace omp_plus::client
{
class ClientRuntime
{
  public:
    static ClientRuntime& instance();

    void setModule(HMODULE module);
    void scheduleBootstrap();
    [[nodiscard]] bool initialize();
    void shutdown() noexcept;
    void requestStop() noexcept;

    [[nodiscard]] bool isRunning() const;
    [[nodiscard]] HMODULE module() const;
    [[nodiscard]] InputManager& input();

  private:
    ClientRuntime() = default;

    HMODULE module_{};
    std::atomic<HANDLE> bootstrapThread_{};
    std::atomic<DWORD> bootstrapThreadId_{};
    std::atomic_bool shutdownRequested_{false};
    mutable std::mutex mutex_;
    Runtime runtime_;
    InputManager input_;
    D3D9RenderBackend* renderModule_{};
    CrashDiagnostics* crashDiagnostics_{};
    GameInputModule* gameInputModule_{};
    RmlUiRuntime* rmlUiModule_{};
    TransportModule* transportModule_{};
    std::atomic_bool running_{false};
};
} // namespace omp_plus::client
