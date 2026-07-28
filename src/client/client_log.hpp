#pragma once

#include <Windows.h>

#include <filesystem>
#include <fstream>
#include <mutex>
#include <string_view>

namespace omp_plus::client
{
class ClientLog
{
  public:
    static ClientLog& instance();

    void initialize(HMODULE module);
    void write(std::string_view message);
    [[nodiscard]] const std::filesystem::path& path() const;

  private:
    ClientLog() = default;

    mutable std::mutex mutex_;
    std::filesystem::path path_;
    std::ofstream stream_;
};
} // namespace omp_plus::client
