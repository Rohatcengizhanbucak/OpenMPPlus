#include <Windows.h>

#include <filesystem>
#include <iostream>

namespace
{
using Initialize = bool (*)();
using Shutdown = void (*)();
using ProtocolVersion = unsigned (*)();
} // namespace

int wmain(int argumentCount, wchar_t** arguments)
{
    if (argumentCount != 4)
    {
        std::cerr << "Expected the client library, UI asset, and license paths.\n";
        return 1;
    }

    const std::filesystem::path assetRoot = arguments[2];
    const std::filesystem::path licenseRoot = arguments[3];
    if (!std::filesystem::is_regular_file(assetRoot / L"foundation.rml") ||
        !std::filesystem::is_regular_file(assetRoot / L"theme.rcss") ||
        !std::filesystem::is_regular_file(assetRoot / L"fonts" / L"LatoLatin-Regular.ttf") ||
        !std::filesystem::is_regular_file(assetRoot / L"fonts" / L"LICENSE.txt") ||
        !std::filesystem::is_regular_file(licenseRoot / L"RmlUi-LICENSE.txt") ||
        !std::filesystem::is_regular_file(licenseRoot / L"FreeType-FTL.txt"))
    {
        std::cerr << "Required UI assets are missing.\n";
        return 2;
    }

    HMODULE module = LoadLibraryW(arguments[1]);
    if (!module)
    {
        std::cerr << "Client library could not be loaded.\n";
        return 3;
    }

    auto initialize = reinterpret_cast<Initialize>(GetProcAddress(module, "OpenMPPlus_Initialize"));
    auto shutdown = reinterpret_cast<Shutdown>(GetProcAddress(module, "OpenMPPlus_Shutdown"));
    auto protocolVersion =
        reinterpret_cast<ProtocolVersion>(GetProcAddress(module, "OpenMPPlus_ProtocolVersion"));
    if (!initialize || !shutdown || !protocolVersion)
    {
        FreeLibrary(module);
        std::cerr << "Required client exports are missing.\n";
        return 4;
    }

    if (!initialize() || protocolVersion() != 1)
    {
        shutdown();
        FreeLibrary(module);
        std::cerr << "Client runtime initialization failed.\n";
        return 5;
    }

    shutdown();
    if (!FreeLibrary(module))
    {
        std::cerr << "Client library could not be unloaded.\n";
        return 6;
    }

    std::cout << "OpenMP+ client load test passed.\n";
    return 0;
}
