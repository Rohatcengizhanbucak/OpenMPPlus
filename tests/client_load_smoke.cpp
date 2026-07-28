#include <Windows.h>

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>

namespace
{
using Initialize = bool (*)();
using Shutdown = void (*)();
using ProtocolVersion = unsigned (*)();
using WriteDiagnosticSnapshot = bool (*)();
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

    const std::filesystem::path diagnosticRoot =
        std::filesystem::temp_directory_path() /
        (L"openmp-plus-diagnostic-smoke-" + std::to_wstring(GetCurrentProcessId()));
    std::error_code cleanupError;
    std::filesystem::remove_all(diagnosticRoot, cleanupError);
    std::filesystem::create_directories(diagnosticRoot, cleanupError);
    if (cleanupError ||
        !SetEnvironmentVariableW(L"OPENMP_PLUS_DIAGNOSTIC_ROOT",
                                 diagnosticRoot.c_str()))
    {
        std::cerr << "Diagnostic smoke directory could not be prepared.\n";
        return 3;
    }

    HMODULE module = LoadLibraryW(arguments[1]);
    if (!module)
    {
        std::cerr << "Client library could not be loaded.\n";
        return 4;
    }

    auto initialize = reinterpret_cast<Initialize>(GetProcAddress(module, "OpenMPPlus_Initialize"));
    auto shutdown = reinterpret_cast<Shutdown>(GetProcAddress(module, "OpenMPPlus_Shutdown"));
    auto protocolVersion =
        reinterpret_cast<ProtocolVersion>(GetProcAddress(module, "OpenMPPlus_ProtocolVersion"));
    auto writeDiagnosticSnapshot = reinterpret_cast<WriteDiagnosticSnapshot>(
        GetProcAddress(module, "OpenMPPlus_WriteDiagnosticSnapshot"));
    if (!initialize || !shutdown || !protocolVersion || !writeDiagnosticSnapshot)
    {
        FreeLibrary(module);
        std::cerr << "Required client exports are missing.\n";
        return 5;
    }

    if (!initialize() || protocolVersion() != 1)
    {
        shutdown();
        FreeLibrary(module);
        std::cerr << "Client runtime initialization failed.\n";
        return 6;
    }

    if (!writeDiagnosticSnapshot())
    {
        shutdown();
        FreeLibrary(module);
        std::cerr << "Manual diagnostic snapshot failed.\n";
        return 7;
    }
    const auto snapshot =
        std::filesystem::directory_iterator(diagnosticRoot);
    const auto report = std::find_if(snapshot, std::filesystem::directory_iterator{},
                                     [](const std::filesystem::directory_entry& entry)
                                     {
                                         return entry.is_regular_file() &&
                                                entry.path().extension() == L".txt";
                                     });
    if (report == std::filesystem::directory_iterator{})
    {
        shutdown();
        FreeLibrary(module);
        std::cerr << "Diagnostic report file was not created.\n";
        return 8;
    }
    std::ifstream reportStream(report->path());
    const std::string reportText((std::istreambuf_iterator<char>(reportStream)),
                                 std::istreambuf_iterator<char>());
    if (reportText.find("OpenMP+ diagnostic report") == std::string::npos ||
        reportText.find("kind=manual") == std::string::npos)
    {
        shutdown();
        FreeLibrary(module);
        std::cerr << "Diagnostic report content is incomplete.\n";
        return 9;
    }

    shutdown();
    if (!FreeLibrary(module))
    {
        std::cerr << "Client library could not be unloaded.\n";
        return 10;
    }
    SetEnvironmentVariableW(L"OPENMP_PLUS_DIAGNOSTIC_ROOT", nullptr);
    std::filesystem::remove_all(diagnosticRoot, cleanupError);

    std::cout << "OpenMP+ client load test passed.\n";
    return 0;
}
