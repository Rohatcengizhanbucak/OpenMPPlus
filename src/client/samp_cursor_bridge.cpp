#include "samp_cursor_bridge.hpp"

#include "client_log.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstring>
#include <sstream>

namespace omp_plus::client
{
namespace
{
constexpr std::uint32_t kSampDlR1EntryPoint = 0x0FDB60;
constexpr std::uintptr_t kSampGameReferenceRva = 0x2ACA3C;
constexpr std::uintptr_t kSampSetCursorModeRva = 0x0A0530;
constexpr std::uintptr_t kSampCursorModeOffset = 0x61;
constexpr int kCursorNone = 0;
constexpr int kCursorLockCameraAndControl = 2;
constexpr std::array<std::byte, 16> kSetCursorModeSignature{
    std::byte{0x55}, std::byte{0x8B}, std::byte{0xEC}, std::byte{0x8B},
    std::byte{0x45}, std::byte{0x08}, std::byte{0x83}, std::byte{0xF8},
    std::byte{0x02}, std::byte{0x56}, std::byte{0x57}, std::byte{0x8B},
    std::byte{0xF1}, std::byte{0x75}, std::byte{0x6F}, std::byte{0x6A},
};

bool readableProtection(DWORD protection)
{
    if ((protection & (PAGE_NOACCESS | PAGE_GUARD)) != 0)
        return false;

    switch (protection & 0xFFU)
    {
    case PAGE_READONLY:
    case PAGE_READWRITE:
    case PAGE_WRITECOPY:
    case PAGE_EXECUTE_READ:
    case PAGE_EXECUTE_READWRITE:
    case PAGE_EXECUTE_WRITECOPY:
        return true;
    default:
        return false;
    }
}

bool readableAddress(const void* address, std::size_t size)
{
    if (!address || size == 0)
        return false;

    MEMORY_BASIC_INFORMATION memory{};
    if (VirtualQuery(address, &memory, sizeof(memory)) != sizeof(memory) ||
        memory.State != MEM_COMMIT || !readableProtection(memory.Protect))
    {
        return false;
    }

    const auto begin = reinterpret_cast<std::uintptr_t>(address);
    const auto end = begin + size;
    const auto regionEnd = reinterpret_cast<std::uintptr_t>(memory.BaseAddress) + memory.RegionSize;
    return end >= begin && end <= regionEnd;
}

bool executableAddress(const void* address)
{
    if (!address)
        return false;

    MEMORY_BASIC_INFORMATION memory{};
    if (VirtualQuery(address, &memory, sizeof(memory)) != sizeof(memory) ||
        memory.State != MEM_COMMIT || (memory.Protect & (PAGE_NOACCESS | PAGE_GUARD)) != 0)
    {
        return false;
    }

    switch (memory.Protect & 0xFFU)
    {
    case PAGE_EXECUTE:
    case PAGE_EXECUTE_READ:
    case PAGE_EXECUTE_READWRITE:
    case PAGE_EXECUTE_WRITECOPY:
        return true;
    default:
        return false;
    }
}

template <typename Value> bool readValue(const void* address, Value& value)
{
    SIZE_T bytesRead{};
    return readableAddress(address, sizeof(Value)) &&
           ReadProcessMemory(GetCurrentProcess(), address, &value, sizeof(Value), &bytesRead) &&
           bytesRead == sizeof(Value);
}

std::uint32_t imageEntryPoint(HMODULE module)
{
    IMAGE_DOS_HEADER dos{};
    if (!readValue(module, dos) || dos.e_magic != IMAGE_DOS_SIGNATURE || dos.e_lfanew <= 0)
        return 0;

    IMAGE_NT_HEADERS32 headers{};
    const auto* headerAddress =
        reinterpret_cast<const std::byte*>(module) + static_cast<std::size_t>(dos.e_lfanew);
    if (!readValue(headerAddress, headers) || headers.Signature != IMAGE_NT_SIGNATURE ||
        headers.OptionalHeader.Magic != IMAGE_NT_OPTIONAL_HDR32_MAGIC)
    {
        return 0;
    }
    return headers.OptionalHeader.AddressOfEntryPoint;
}

bool readFileAt(HANDLE file, DWORD offset, void* destination, DWORD size)
{
    LARGE_INTEGER position{};
    position.QuadPart = offset;
    DWORD bytesRead{};
    return SetFilePointerEx(file, position, nullptr, FILE_BEGIN) &&
           ReadFile(file, destination, size, &bytesRead, nullptr) &&
           bytesRead == size;
}

bool diskImageHasSetCursorModeSignature(HMODULE module)
{
    std::array<wchar_t, 32768> path{};
    const DWORD pathLength =
        GetModuleFileNameW(module, path.data(), static_cast<DWORD>(path.size()));
    if (pathLength == 0 || pathLength >= path.size())
        return false;

    HANDLE file =
        CreateFileW(path.data(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                    nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE)
        return false;

    IMAGE_DOS_HEADER dos{};
    bool matched{};
    if (readFileAt(file, 0, &dos, sizeof(dos)) && dos.e_magic == IMAGE_DOS_SIGNATURE &&
        dos.e_lfanew > 0)
    {
        IMAGE_NT_HEADERS32 headers{};
        if (readFileAt(file, static_cast<DWORD>(dos.e_lfanew), &headers, sizeof(headers)) &&
            headers.Signature == IMAGE_NT_SIGNATURE &&
            headers.OptionalHeader.Magic == IMAGE_NT_OPTIONAL_HDR32_MAGIC)
        {
            const DWORD sectionTable =
                static_cast<DWORD>(dos.e_lfanew) + sizeof(DWORD) + sizeof(IMAGE_FILE_HEADER) +
                headers.FileHeader.SizeOfOptionalHeader;
            for (WORD index = 0; index < headers.FileHeader.NumberOfSections; ++index)
            {
                IMAGE_SECTION_HEADER section{};
                const DWORD sectionOffset = sectionTable + index * sizeof(section);
                if (!readFileAt(file, sectionOffset, &section, sizeof(section)))
                    break;

                const std::uint32_t sectionSize =
                    std::max(section.Misc.VirtualSize, section.SizeOfRawData);
                if (kSampSetCursorModeRva < section.VirtualAddress ||
                    kSampSetCursorModeRva + kSetCursorModeSignature.size() >
                        static_cast<std::uintptr_t>(section.VirtualAddress) + sectionSize)
                {
                    continue;
                }

                const std::uintptr_t rawOffset =
                    section.PointerToRawData + (kSampSetCursorModeRva - section.VirtualAddress);
                if (rawOffset > MAXDWORD)
                    break;

                std::array<std::byte, kSetCursorModeSignature.size()> bytes{};
                matched = readFileAt(file, static_cast<DWORD>(rawOffset), bytes.data(),
                                     static_cast<DWORD>(bytes.size())) &&
                          bytes == kSetCursorModeSignature;
                break;
            }
        }
    }
    CloseHandle(file);
    return matched;
}

bool runtimeSupportsSetCursorMode(const std::byte* address, bool& chained)
{
    chained = false;
    std::array<std::byte, kSetCursorModeSignature.size()> bytes{};
    SIZE_T bytesRead{};
    if (!executableAddress(address) ||
        !ReadProcessMemory(GetCurrentProcess(), address, bytes.data(), bytes.size(), &bytesRead) ||
        bytesRead != bytes.size())
    {
        return false;
    }

    if (bytes == kSetCursorModeSignature)
        return true;
    if (bytes[0] != std::byte{0xE9})
        return false;

    std::int32_t displacement{};
    std::memcpy(&displacement, bytes.data() + 1, sizeof(displacement));
    chained = executableAddress(address + 5 + displacement);
    return chained;
}

bool invokeSetCursorMode(SampCursorBridge::SetCursorModeFunction function,
                         void* game,
                         int mode,
                         BOOL immediatelyHideCursor) noexcept
{
    __try
    {
        function(game, mode, immediatelyHideCursor);
        return true;
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        return false;
    }
}
} // namespace

bool SampCursorBridge::acquire()
{
    if (owned_)
        return true;

    HMODULE module = GetModuleHandleW(L"samp.dll");
    if (!module || imageEntryPoint(module) != kSampDlR1EntryPoint)
    {
        if (module && !unsupportedProfileLogged_)
        {
            ClientLog::instance().write(
                "SA-MP cursor bridge unavailable: client profile is not 0.3.DL-R1.");
            unsupportedProfileLogged_ = true;
        }
        return false;
    }

    auto* base = reinterpret_cast<std::byte*>(module);
    auto* functionAddress = base + kSampSetCursorModeRva;
    bool chained{};
    if (!diskImageHasSetCursorModeSignature(module) ||
        !runtimeSupportsSetCursorMode(functionAddress, chained))
    {
        if (!unsupportedProfileLogged_)
        {
            ClientLog::instance().write(
                "SA-MP cursor bridge unavailable: SetCursorMode signature mismatch.");
            unsupportedProfileLogged_ = true;
        }
        return false;
    }
    if (chained)
        ClientLog::instance().write(
            "SA-MP cursor bridge chained through an existing SetCursorMode detour.");

    void* game{};
    if (!readValue(base + kSampGameReferenceRva, game) || !game)
    {
        ClientLog::instance().write("SA-MP cursor bridge waiting for the CGame instance.");
        return false;
    }

    int currentMode{};
    if (!readValue(static_cast<std::byte*>(game) + kSampCursorModeOffset, currentMode))
        return false;
    if (currentMode != kCursorNone)
    {
        std::ostringstream message;
        message << "SA-MP cursor bridge did not take ownership: currentMode=" << currentMode << '.';
        ClientLog::instance().write(message.str());
        return false;
    }

    const auto setCursorMode = reinterpret_cast<SetCursorModeFunction>(functionAddress);
    if (!invokeSetCursorMode(setCursorMode, game, kCursorLockCameraAndControl, FALSE))
    {
        ClientLog::instance().write("SA-MP cursor bridge acquire call raised an exception.");
        return false;
    }

    int activeMode{};
    if (!readValue(static_cast<std::byte*>(game) + kSampCursorModeOffset, activeMode) ||
        activeMode != kCursorLockCameraAndControl)
    {
        static_cast<void>(invokeSetCursorMode(setCursorMode, game, kCursorNone, TRUE));
        ClientLog::instance().write("SA-MP cursor bridge acquire was not acknowledged by CGame.");
        return false;
    }

    module_ = module;
    game_ = game;
    setCursorMode_ = setCursorMode;
    previousMode_ = currentMode;
    owned_ = true;
    ClientLog::instance().write(
        "SA-MP cursor mode acquired: profile=0.3.DL-R1 previous=0 active=2.");
    return true;
}

void SampCursorBridge::release() noexcept
{
    if (!owned_)
        return;

    bool released{};
    int currentMode{-1};
    int finalMode{-1};
    HMODULE currentModule = GetModuleHandleW(L"samp.dll");
    void* currentGame{};
    const bool sameModule = currentModule && currentModule == module_;
    const auto* base = reinterpret_cast<const std::byte*>(currentModule);
    const bool sameGame =
        sameModule && readValue(base + kSampGameReferenceRva, currentGame) && currentGame == game_;
    const bool currentModeKnown =
        sameGame &&
        readValue(static_cast<const std::byte*>(currentGame) + kSampCursorModeOffset, currentMode);

    if (currentModeKnown && currentMode == kCursorLockCameraAndControl &&
        invokeSetCursorMode(setCursorMode_, currentGame, previousMode_, TRUE))
    {
        released =
            readValue(static_cast<const std::byte*>(currentGame) + kSampCursorModeOffset, finalMode) &&
            finalMode == previousMode_;
    }

    std::ostringstream message;
    message << "SA-MP cursor mode release: sameModule=" << sameModule
            << " sameGame=" << sameGame << " currentMode=" << currentMode
            << " finalMode=" << finalMode << " released=" << released << '.';
    ClientLog::instance().write(message.str());
    clearOwnership();
}

bool SampCursorBridge::ownsCursor() const noexcept
{
    return owned_;
}

void SampCursorBridge::clearOwnership() noexcept
{
    module_ = nullptr;
    game_ = nullptr;
    setCursorMode_ = nullptr;
    previousMode_ = kCursorNone;
    owned_ = false;
}
} // namespace omp_plus::client
