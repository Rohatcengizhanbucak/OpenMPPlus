#pragma once

#include "openmp_plus/input_manager.hpp"
#include "openmp_plus/runtime.hpp"

#include <Windows.h>

#include <atomic>

namespace omp_plus::client
{
class ClientRuntime
{
  public:
    static ClientRuntime& instance();

    void setModule(HMODULE module);
    [[nodiscard]] bool initialize();
    void shutdown() noexcept;

    [[nodiscard]] bool isRunning() const;
    [[nodiscard]] HMODULE module() const;
    [[nodiscard]] InputManager& input();

  private:
    ClientRuntime() = default;

    HMODULE module_{};
    Runtime runtime_;
    InputManager input_;
    std::atomic_bool running_{false};
};
} // namespace omp_plus::client
