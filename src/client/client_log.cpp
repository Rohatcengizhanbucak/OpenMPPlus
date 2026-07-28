#include "client_log.hpp"

#include <array>
#include <iomanip>

namespace omp_plus::client
{
ClientLog& ClientLog::instance()
{
    static ClientLog log;
    return log;
}

void ClientLog::initialize(HMODULE)
{
    std::lock_guard lock(mutex_);
    if (stream_.is_open())
        return;

    std::array<wchar_t, 32768> localAppData{};
    const DWORD length = GetEnvironmentVariableW(L"LOCALAPPDATA", localAppData.data(),
                                                 static_cast<DWORD>(localAppData.size()));
    if (length > 0 && length < localAppData.size())
        path_ = std::filesystem::path(localAppData.data()) / L"OpenMPPlus" / L"client.log";
    else
        path_ = std::filesystem::temp_directory_path() / L"OpenMPPlus" / L"client.log";

    std::error_code error;
    std::filesystem::create_directories(path_.parent_path(), error);
    stream_.open(path_, std::ios::app);
}

void ClientLog::write(std::string_view message)
{
    std::lock_guard lock(mutex_);

    std::string debugMessage{"[OpenMP+] "};
    debugMessage.append(message);
    debugMessage.push_back('\n');
    OutputDebugStringA(debugMessage.c_str());

    if (!stream_.is_open())
        return;

    SYSTEMTIME time{};
    GetLocalTime(&time);
    stream_ << std::setfill('0') << '[' << std::setw(4) << time.wYear << '-' << std::setw(2)
            << time.wMonth << '-' << std::setw(2) << time.wDay << ' ' << std::setw(2) << time.wHour
            << ':' << std::setw(2) << time.wMinute << ':' << std::setw(2) << time.wSecond << '.'
            << std::setw(3) << time.wMilliseconds << "] " << message << '\n';
    stream_.flush();
}

const std::filesystem::path& ClientLog::path() const
{
    return path_;
}
} // namespace omp_plus::client
