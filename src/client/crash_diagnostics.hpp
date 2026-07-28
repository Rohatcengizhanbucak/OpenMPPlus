#pragma once

#include "openmp_plus/runtime.hpp"

#include <Windows.h>

#include <atomic>
#include <string_view>

namespace omp_plus::client
{
class CrashDiagnostics final : public Module
{
  public:
    explicit CrashDiagnostics(HMODULE module);
    ~CrashDiagnostics() override;

    [[nodiscard]] std::string_view name() const override;
    [[nodiscard]] bool start() override;
    void stop() noexcept override;

    [[nodiscard]] static bool writeManualSnapshot() noexcept;

  private:
    [[nodiscard]] bool initializeRoot() noexcept;
    [[nodiscard]] bool writeReport(EXCEPTION_POINTERS* exception, bool writeDump) noexcept;
    static LONG WINAPI unhandledExceptionFilter(EXCEPTION_POINTERS* exception) noexcept;

    static std::atomic<CrashDiagnostics*> active_;
    static std::atomic_flag writing_;

    HMODULE module_{};
    LPTOP_LEVEL_EXCEPTION_FILTER previousFilter_{};
    wchar_t root_[32768]{};
    bool activeHandler_{};
};
} // namespace omp_plus::client
