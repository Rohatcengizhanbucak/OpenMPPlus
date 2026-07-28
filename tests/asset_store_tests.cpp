#include "test_support.hpp"

#include "openmp_plus/asset_store.hpp"

#include <filesystem>
#include <string>

void runAssetStoreTests()
{
    using namespace omp_plus;

    const std::filesystem::path root =
        std::filesystem::temp_directory_path() / "openmp-plus-assets";
    const AssetStore store(root);

    const auto document = store.resolve("ui/foundation.rml");
    OMP_REQUIRE(document.has_value());
    OMP_REQUIRE(*document == (store.root() / "ui" / "foundation.rml").lexically_normal());

    const auto normalized = store.resolve("ui/./theme.rcss");
    OMP_REQUIRE(normalized.has_value());
    OMP_REQUIRE(*normalized == (store.root() / "ui" / "theme.rcss").lexically_normal());

    OMP_REQUIRE(!store.resolve("").has_value());
    OMP_REQUIRE(!store.resolve("../foundation.rml").has_value());
    OMP_REQUIRE(!store.resolve("ui/../../foundation.rml").has_value());
    OMP_REQUIRE(!store.resolve("/absolute/foundation.rml").has_value());
    OMP_REQUIRE(!store.resolve("C:\\absolute\\foundation.rml").has_value());
    OMP_REQUIRE(!store.resolve("C:/absolute/foundation.rml").has_value());
    OMP_REQUIRE(!store.resolve("\\\\server\\share\\foundation.rml").has_value());
    OMP_REQUIRE(!store.resolve("ui\\..\\foundation.rml").has_value());

    std::string embeddedNull{"ui/good.rml"};
    embeddedNull.push_back('\0');
    embeddedNull.append("../bad.rml");
    OMP_REQUIRE(!store.resolve(embeddedNull).has_value());

    const AssetStore emptyStore({});
    OMP_REQUIRE(emptyStore.root().empty());
    OMP_REQUIRE(!emptyStore.resolve("foundation.rml").has_value());
}
