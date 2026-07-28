#include "client_runtime.hpp"

#include <Windows.h>

BOOL APIENTRY DllMain(HMODULE module, DWORD reason, LPVOID)
{
    if (reason == DLL_PROCESS_ATTACH)
    {
        DisableThreadLibraryCalls(module);
        omp_plus::client::ClientRuntime::instance().setModule(module);
    }
    return TRUE;
}
