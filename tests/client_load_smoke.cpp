#include <Windows.h>

#include <iostream>

namespace
{
using Initialize = bool (*)();
using Shutdown = void (*)();
using ProtocolVersion = unsigned (*)();
} // namespace

int wmain(int argumentCount, wchar_t** arguments)
{
    if (argumentCount != 2)
    {
        std::cerr << "Expected the client library path.\n";
        return 1;
    }

    HMODULE module = LoadLibraryW(arguments[1]);
    if (!module)
    {
        std::cerr << "Client library could not be loaded.\n";
        return 2;
    }

    auto initialize = reinterpret_cast<Initialize>(GetProcAddress(module, "OpenMPPlus_Initialize"));
    auto shutdown = reinterpret_cast<Shutdown>(GetProcAddress(module, "OpenMPPlus_Shutdown"));
    auto protocolVersion =
        reinterpret_cast<ProtocolVersion>(GetProcAddress(module, "OpenMPPlus_ProtocolVersion"));
    if (!initialize || !shutdown || !protocolVersion)
    {
        FreeLibrary(module);
        std::cerr << "Required client exports are missing.\n";
        return 3;
    }

    if (!initialize() || protocolVersion() != 1)
    {
        shutdown();
        FreeLibrary(module);
        std::cerr << "Client runtime initialization failed.\n";
        return 4;
    }

    shutdown();
    if (!FreeLibrary(module))
    {
        std::cerr << "Client library could not be unloaded.\n";
        return 5;
    }

    std::cout << "OpenMP+ client load test passed.\n";
    return 0;
}
