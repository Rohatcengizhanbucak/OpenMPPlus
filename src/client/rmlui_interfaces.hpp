#pragma once

#include "openmp_plus/asset_store.hpp"

#include <RmlUi/Core/FileInterface.h>
#include <RmlUi/Core/SystemInterface.h>

#include <Windows.h>

#include <chrono>
#include <filesystem>

namespace omp_plus::client
{
class RmlUiSystemInterface final : public Rml::SystemInterface
{
  public:
    double GetElapsedTime() override;
    void JoinPath(Rml::String& translatedPath, const Rml::String& documentPath,
                  const Rml::String& path) override;
    bool LogMessage(Rml::Log::Type type, const Rml::String& message) override;
    void SetMouseCursor(const Rml::String& cursorName) override;
    void setWindow(HWND window);
    void setNativeCursorUpdatesEnabled(bool enabled) noexcept;

  private:
    const std::chrono::steady_clock::time_point startedAt_{std::chrono::steady_clock::now()};
    HWND window_{};
    bool nativeCursorUpdatesEnabled_{};
};

class RmlUiFileInterface final : public Rml::FileInterface
{
  public:
    explicit RmlUiFileInterface(AssetStore store);

    Rml::FileHandle Open(const Rml::String& path) override;
    void Close(Rml::FileHandle file) override;
    std::size_t Read(void* buffer, std::size_t size, Rml::FileHandle file) override;
    bool Seek(Rml::FileHandle file, long offset, int origin) override;
    std::size_t Tell(Rml::FileHandle file) override;
    std::size_t Length(Rml::FileHandle file) override;

    [[nodiscard]] const std::filesystem::path& root() const;

  private:
    struct OpenFile;

    AssetStore store_;
};
} // namespace omp_plus::client
