#include "crash_diagnostics.hpp"

#include "client_log.hpp"
#include "openmp_plus/protocol.hpp"
#include "openmp_plus/version.hpp"

#include <DbgHelp.h>
#include <TlHelp32.h>

#include <array>
#include <cstdio>
#include <filesystem>

namespace omp_plus::client
{
namespace
{
bool writeBytes(HANDLE file, const char* bytes, std::size_t size) noexcept
{
    DWORD written{};
    return file != INVALID_HANDLE_VALUE && size <= MAXDWORD &&
           WriteFile(file, bytes, static_cast<DWORD>(size), &written, nullptr) != FALSE &&
           written == size;
}

template <typename... Arguments>
bool writeFormat(HANDLE file, const char* format, Arguments... arguments) noexcept
{
    std::array<char, 4096> buffer{};
    const int length = std::snprintf(buffer.data(), buffer.size(), format, arguments...);
    return length > 0 && static_cast<std::size_t>(length) < buffer.size() &&
           writeBytes(file, buffer.data(), static_cast<std::size_t>(length));
}

void writeLoadedModules(HANDLE file) noexcept
{
    const DWORD processId = GetCurrentProcessId();
    HANDLE snapshot =
        CreateToolhelp32Snapshot(TH32CS_SNAPMODULE | TH32CS_SNAPMODULE32, processId);
    if (snapshot == INVALID_HANDLE_VALUE)
        return;

    MODULEENTRY32W module{};
    module.dwSize = sizeof(module);
    if (Module32FirstW(snapshot, &module))
    {
        static_cast<void>(writeFormat(file, "\n[modules]\n"));
        do
        {
            std::array<char, MAX_PATH * 4> moduleName{};
            std::array<char, 32768> modulePath{};
            WideCharToMultiByte(CP_UTF8, 0, module.szModule, -1, moduleName.data(),
                                static_cast<int>(moduleName.size()), nullptr, nullptr);
            WideCharToMultiByte(CP_UTF8, 0, module.szExePath, -1, modulePath.data(),
                                static_cast<int>(modulePath.size()), nullptr, nullptr);
            static_cast<void>(writeFormat(
                file, "base=0x%p size=%lu name=%s path=%s\n", module.modBaseAddr,
                static_cast<unsigned long>(module.modBaseSize), moduleName.data(),
                modulePath.data()));
        } while (Module32NextW(snapshot, &module));
    }
    CloseHandle(snapshot);
}
} // namespace

std::atomic<CrashDiagnostics*> CrashDiagnostics::active_{};
std::atomic_flag CrashDiagnostics::writing_ = ATOMIC_FLAG_INIT;

CrashDiagnostics::CrashDiagnostics(HMODULE module) : module_(module) {}

CrashDiagnostics::~CrashDiagnostics()
{
    stop();
}

std::string_view CrashDiagnostics::name() const
{
    return "crash_diagnostics";
}

bool CrashDiagnostics::start()
{
    if (activeHandler_)
        return true;
    if (!initializeRoot())
        return false;

    CrashDiagnostics* expected{};
    if (!active_.compare_exchange_strong(expected, this))
        return expected == this;

    previousFilter_ = SetUnhandledExceptionFilter(&CrashDiagnostics::unhandledExceptionFilter);
    activeHandler_ = true;
    ClientLog::instance().write("Crash diagnostics handler initialized.");
    return true;
}

void CrashDiagnostics::stop() noexcept
{
    if (!activeHandler_)
        return;
    SetUnhandledExceptionFilter(previousFilter_);
    CrashDiagnostics* expected = this;
    static_cast<void>(active_.compare_exchange_strong(expected, nullptr));
    previousFilter_ = nullptr;
    activeHandler_ = false;
}

bool CrashDiagnostics::writeManualSnapshot() noexcept
{
    CrashDiagnostics* diagnostics = active_.load();
    return diagnostics && diagnostics->writeReport(nullptr, false);
}

bool CrashDiagnostics::initializeRoot() noexcept
{
    const DWORD overrideLength =
        GetEnvironmentVariableW(L"OPENMP_PLUS_DIAGNOSTIC_ROOT", root_,
                                static_cast<DWORD>(std::size(root_)));
    if (overrideLength == 0 || overrideLength >= std::size(root_))
    {
        const DWORD localLength =
            GetEnvironmentVariableW(L"LOCALAPPDATA", root_,
                                    static_cast<DWORD>(std::size(root_)));
        if (localLength == 0 || localLength >= std::size(root_))
        {
            const DWORD temporaryLength =
                GetTempPathW(static_cast<DWORD>(std::size(root_)), root_);
            if (temporaryLength == 0 || temporaryLength >= std::size(root_))
                return false;
        }

        const std::size_t length = wcsnlen_s(root_, std::size(root_));
        constexpr wchar_t suffix[] = L"\\OpenMPPlus\\diagnostics";
        if (length + std::size(suffix) >= std::size(root_))
            return false;
        wcscat_s(root_, suffix);
    }

    std::error_code error;
    std::filesystem::create_directories(root_, error);
    return !error && std::filesystem::is_directory(root_, error);
}

bool CrashDiagnostics::writeReport(EXCEPTION_POINTERS* exception, bool writeDump) noexcept
{
    if (writing_.test_and_set())
        return false;

    SYSTEMTIME time{};
    GetSystemTime(&time);
    wchar_t baseName[160]{};
    swprintf_s(baseName, L"diagnostic-%04u%02u%02uT%02u%02u%02u.%03uZ-p%lu-t%lu",
               time.wYear, time.wMonth, time.wDay, time.wHour, time.wMinute,
               time.wSecond, time.wMilliseconds,
               static_cast<unsigned long>(GetCurrentProcessId()),
               static_cast<unsigned long>(GetCurrentThreadId()));

    wchar_t reportPath[32768]{};
    swprintf_s(reportPath, L"%ls\\%ls.txt", root_, baseName);
    HANDLE report = CreateFileW(reportPath, GENERIC_WRITE, FILE_SHARE_READ, nullptr,
                                CREATE_NEW, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (report == INVALID_HANDLE_VALUE)
    {
        writing_.clear();
        return false;
    }

    static_cast<void>(writeFormat(report, "OpenMP+ diagnostic report\n"));
    static_cast<void>(writeFormat(report, "version=%u.%u.%u\n", kVersion.major,
                                  kVersion.minor, kVersion.patch));
    static_cast<void>(
        writeFormat(report, "protocol=%u\n", protocol::kProtocolVersion));
    static_cast<void>(writeFormat(report, "process_id=%lu\nthread_id=%lu\n",
                                  static_cast<unsigned long>(GetCurrentProcessId()),
                                  static_cast<unsigned long>(GetCurrentThreadId())));
    static_cast<void>(writeFormat(report, "kind=%s\n", exception ? "crash" : "manual"));

    wchar_t executablePath[32768]{};
    wchar_t modulePath[32768]{};
    GetModuleFileNameW(nullptr, executablePath, static_cast<DWORD>(std::size(executablePath)));
    GetModuleFileNameW(module_, modulePath, static_cast<DWORD>(std::size(modulePath)));
    std::array<char, 32768> executableUtf8{};
    std::array<char, 32768> moduleUtf8{};
    WideCharToMultiByte(CP_UTF8, 0, executablePath, -1, executableUtf8.data(),
                        static_cast<int>(executableUtf8.size()), nullptr, nullptr);
    WideCharToMultiByte(CP_UTF8, 0, modulePath, -1, moduleUtf8.data(),
                        static_cast<int>(moduleUtf8.size()), nullptr, nullptr);
    static_cast<void>(writeFormat(report, "executable=%s\nmodule=%s\n",
                                  executableUtf8.data(), moduleUtf8.data()));

    if (exception && exception->ExceptionRecord)
    {
        static_cast<void>(writeFormat(
            report, "exception_code=0x%08lX\nexception_address=0x%p\n",
            static_cast<unsigned long>(exception->ExceptionRecord->ExceptionCode),
            exception->ExceptionRecord->ExceptionAddress));
#if defined(_M_IX86)
        if (exception->ContextRecord)
        {
            const CONTEXT& context = *exception->ContextRecord;
            static_cast<void>(writeFormat(
                report,
                "eax=0x%08lX ebx=0x%08lX ecx=0x%08lX edx=0x%08lX\n"
                "esi=0x%08lX edi=0x%08lX ebp=0x%08lX esp=0x%08lX "
                "eip=0x%08lX eflags=0x%08lX\n",
                context.Eax, context.Ebx, context.Ecx, context.Edx, context.Esi,
                context.Edi, context.Ebp, context.Esp, context.Eip, context.EFlags));
        }
#endif
    }

    const std::filesystem::path& clientLog = ClientLog::instance().path();
    std::array<char, 32768> logUtf8{};
    WideCharToMultiByte(CP_UTF8, 0, clientLog.c_str(), -1, logUtf8.data(),
                        static_cast<int>(logUtf8.size()), nullptr, nullptr);
    static_cast<void>(writeFormat(report, "client_log=%s\n", logUtf8.data()));
    writeLoadedModules(report);
    FlushFileBuffers(report);
    CloseHandle(report);

    bool dumpWritten = true;
    if (writeDump && exception)
    {
        wchar_t dumpPath[32768]{};
        swprintf_s(dumpPath, L"%ls\\%ls.dmp", root_, baseName);
        HANDLE dump = CreateFileW(dumpPath, GENERIC_WRITE, 0, nullptr, CREATE_NEW,
                                  FILE_ATTRIBUTE_NORMAL, nullptr);
        if (dump != INVALID_HANDLE_VALUE)
        {
            MINIDUMP_EXCEPTION_INFORMATION information{
                .ThreadId = GetCurrentThreadId(),
                .ExceptionPointers = exception,
                .ClientPointers = FALSE};
            constexpr MINIDUMP_TYPE dumpType = static_cast<MINIDUMP_TYPE>(
                MiniDumpNormal | MiniDumpWithThreadInfo | MiniDumpWithUnloadedModules);
            dumpWritten =
                MiniDumpWriteDump(GetCurrentProcess(), GetCurrentProcessId(), dump,
                                  dumpType, &information, nullptr, nullptr) != FALSE;
            CloseHandle(dump);
            if (!dumpWritten)
                DeleteFileW(dumpPath);
        }
        else
        {
            dumpWritten = false;
        }
    }

    writing_.clear();
    return dumpWritten;
}

LONG WINAPI CrashDiagnostics::unhandledExceptionFilter(
    EXCEPTION_POINTERS* exception) noexcept
{
    CrashDiagnostics* diagnostics = active_.load();
    if (!diagnostics)
        return EXCEPTION_CONTINUE_SEARCH;

    static_cast<void>(diagnostics->writeReport(exception, true));
    if (diagnostics->previousFilter_ &&
        diagnostics->previousFilter_ != &CrashDiagnostics::unhandledExceptionFilter)
    {
        return diagnostics->previousFilter_(exception);
    }
    return EXCEPTION_CONTINUE_SEARCH;
}
} // namespace omp_plus::client
