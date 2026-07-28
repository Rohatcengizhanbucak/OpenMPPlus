#pragma once

#include <filesystem>
#include <optional>
#include <string_view>

namespace omp_plus
{
class AssetStore
{
  public:
    explicit AssetStore(std::filesystem::path root);

    [[nodiscard]] const std::filesystem::path& root() const;
    [[nodiscard]] std::optional<std::filesystem::path> resolve(std::string_view resource) const;

  private:
    std::filesystem::path root_;
};
} // namespace omp_plus
