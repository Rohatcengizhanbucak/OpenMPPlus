#include "openmp_plus/asset_store.hpp"

#include <string>
#include <system_error>

namespace omp_plus
{
namespace
{
bool isWithin(const std::filesystem::path& root, const std::filesystem::path& candidate)
{
    auto rootPart = root.begin();
    auto candidatePart = candidate.begin();
    while (rootPart != root.end() && candidatePart != candidate.end())
    {
        if (*rootPart != *candidatePart)
            return false;
        ++rootPart;
        ++candidatePart;
    }
    return rootPart == root.end();
}

bool hasForeignRootOrSeparator(std::string_view resource)
{
    return resource.find('\\') != std::string_view::npos ||
           (resource.size() >= 2 && resource[1] == ':');
}
} // namespace

AssetStore::AssetStore(std::filesystem::path root)
{
    if (root.empty())
        return;

    root_ = std::move(root).lexically_normal();
    std::error_code error;
    const std::filesystem::path canonical = std::filesystem::weakly_canonical(root_, error);
    if (!error)
        root_ = canonical;
}

const std::filesystem::path& AssetStore::root() const
{
    return root_;
}

std::optional<std::filesystem::path> AssetStore::resolve(std::string_view resource) const
{
    constexpr std::size_t kMaximumResourcePath = 1024;
    if (root_.empty() || resource.empty() || resource.size() > kMaximumResourcePath ||
        resource.find('\0') != std::string_view::npos || hasForeignRootOrSeparator(resource))
    {
        return std::nullopt;
    }

    const std::filesystem::path relative{std::string(resource)};
    if (relative.empty() || relative.is_absolute() || relative.has_root_name() ||
        relative.has_root_directory())
    {
        return std::nullopt;
    }

    for (const std::filesystem::path& component : relative)
    {
        if (component == "..")
            return std::nullopt;
    }

    const std::filesystem::path normalized = relative.lexically_normal();
    if (normalized.empty() || normalized == ".")
        return std::nullopt;

    std::error_code error;
    const std::filesystem::path resolved =
        std::filesystem::weakly_canonical(root_ / normalized, error);
    if (error || !isWithin(root_, resolved))
        return std::nullopt;

    return resolved;
}
} // namespace omp_plus
