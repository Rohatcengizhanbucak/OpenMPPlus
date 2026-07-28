#include "game_input_module.hpp"

#include "client_log.hpp"
#include "rmlui_runtime.hpp"
#include "transport_module.hpp"

#include <algorithm>
#include <array>
#include <cstring>
#include <vector>

namespace omp_plus::client
{
namespace
{
constexpr std::array<std::byte, 10> kGtaSa10UsUpdatePadsSignature{
    std::byte{0x56}, std::byte{0x57}, std::byte{0xE9}, std::byte{0x36}, std::byte{0x1A},
    std::byte{0xEC}, std::byte{0xFF}, std::byte{0xE8}, std::byte{0xE4}, std::byte{0xD5}};
constexpr std::uintptr_t kGtaPadBaseRva = 0x773458;
constexpr std::uintptr_t kGtaOldKeyStateRva = 0x772F20;
constexpr std::uintptr_t kGtaNewKeyStateRva = 0x773190;
constexpr std::uintptr_t kGtaPcTempMouseStateRva = 0x773404;
constexpr std::uintptr_t kGtaNewMouseStateRva = 0x773418;
constexpr std::uintptr_t kGtaOldMouseStateRva = 0x77342C;
constexpr std::uintptr_t kGetPadRva = 0x13FB70;
constexpr std::uintptr_t kPadClearRva = 0x141A70;
constexpr std::uintptr_t kClearMouseHistoryRva = 0x141BD0;
constexpr std::size_t kGtaPadStride = 0x134;
constexpr unsigned kGtaPadCount = 2;
constexpr std::size_t kControllerStateSize = 0x30;
constexpr std::size_t kKeyboardStateSize = 0x270;
constexpr std::size_t kMouseStateSize = 0x14;
constexpr std::array<std::size_t, 5> kControllerStateOffsets{0x00, 0x30, 0x78, 0xA8, 0xD8};
constexpr std::size_t kSteeringBufferOffset = 0x60;
constexpr std::size_t kDrunkDrivingBufferUsedOffset = 0x74;

using GetPadFunction = void*(__cdecl*)(int);
using PadClearFunction = void(__thiscall*)(void*, bool, bool);
using ClearMouseHistoryFunction = void(__cdecl*)();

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

bool imageContainsRva(HMODULE module, std::uintptr_t rva, std::size_t size)
{
    IMAGE_DOS_HEADER dos{};
    if (!readValue(module, dos) || dos.e_magic != IMAGE_DOS_SIGNATURE || dos.e_lfanew <= 0)
        return false;

    IMAGE_NT_HEADERS32 headers{};
    const auto* headerAddress =
        reinterpret_cast<const std::byte*>(module) + static_cast<std::size_t>(dos.e_lfanew);
    if (!readValue(headerAddress, headers) || headers.Signature != IMAGE_NT_SIGNATURE ||
        headers.OptionalHeader.Magic != IMAGE_NT_OPTIONAL_HDR32_MAGIC)
    {
        return false;
    }

    const std::size_t imageSize = headers.OptionalHeader.SizeOfImage;
    return rva <= imageSize && size <= imageSize - rva;
}

bool writeMemory(void* destination, const void* source, std::size_t size)
{
    DWORD previousProtection{};
    if (!destination || !source || size == 0 ||
        !VirtualProtect(destination, size, PAGE_EXECUTE_READWRITE, &previousProtection))
    {
        return false;
    }

    std::memcpy(destination, source, size);
    FlushInstructionCache(GetCurrentProcess(), destination, size);
    DWORD ignored{};
    static_cast<void>(VirtualProtect(destination, size, previousProtection, &ignored));
    return true;
}

template <typename Function>
Function* findImportSlot(HMODULE module, const char* libraryName, const char* functionName)
{
    IMAGE_DOS_HEADER dos{};
    if (!readValue(module, dos) || dos.e_magic != IMAGE_DOS_SIGNATURE || dos.e_lfanew <= 0)
        return nullptr;

    IMAGE_NT_HEADERS32 headers{};
    auto* base = reinterpret_cast<std::byte*>(module);
    if (!readValue(base + dos.e_lfanew, headers) || headers.Signature != IMAGE_NT_SIGNATURE ||
        headers.OptionalHeader.Magic != IMAGE_NT_OPTIONAL_HDR32_MAGIC)
    {
        return nullptr;
    }

    const IMAGE_DATA_DIRECTORY directory =
        headers.OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT];
    if (directory.VirtualAddress == 0 || directory.Size < sizeof(IMAGE_IMPORT_DESCRIPTOR) ||
        !imageContainsRva(module, directory.VirtualAddress, directory.Size))
    {
        return nullptr;
    }

    auto* descriptor =
        reinterpret_cast<IMAGE_IMPORT_DESCRIPTOR*>(base + directory.VirtualAddress);
    for (; descriptor->Name != 0; ++descriptor)
    {
        const char* name = reinterpret_cast<const char*>(base + descriptor->Name);
        if (!readableAddress(name, 1) || _stricmp(name, libraryName) != 0)
            continue;

        const DWORD namesRva =
            descriptor->OriginalFirstThunk != 0 ? descriptor->OriginalFirstThunk
                                                : descriptor->FirstThunk;
        auto* names = reinterpret_cast<IMAGE_THUNK_DATA32*>(base + namesRva);
        auto* addresses = reinterpret_cast<IMAGE_THUNK_DATA32*>(base + descriptor->FirstThunk);
        for (; names->u1.AddressOfData != 0; ++names, ++addresses)
        {
            if (IMAGE_SNAP_BY_ORDINAL32(names->u1.Ordinal))
                continue;

            auto* import =
                reinterpret_cast<IMAGE_IMPORT_BY_NAME*>(base + names->u1.AddressOfData);
            if (readableAddress(import, sizeof(IMAGE_IMPORT_BY_NAME)) &&
                std::strcmp(reinterpret_cast<const char*>(import->Name), functionName) == 0)
            {
                return reinterpret_cast<Function*>(&addresses->u1.Function);
            }
        }
    }
    return nullptr;
}

void zeroRange(std::byte* executable, std::uintptr_t rva, std::size_t size)
{
    if (!executable || !imageContainsRva(reinterpret_cast<HMODULE>(executable), rva, size))
        return;

    void* memory = executable + rva;
    if (!readableAddress(memory, size))
        return;

    __try
    {
        std::memset(memory, 0, size);
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
    }
}
} // namespace

std::atomic<GameInputModule*> GameInputModule::activeInstance_{};

GameInputModule::GameInputModule(TransportModule& transport, RmlUiRuntime& rmlUi)
    : transport_(transport), rmlUi_(rmlUi)
{
}

GameInputModule::~GameInputModule()
{
    stop();
}

std::string_view GameInputModule::name() const
{
    return "game_input";
}

bool GameInputModule::start()
{
    if (active_.exchange(true))
        return true;

    executable_ = GetModuleHandleW(nullptr);
    if (!supportsExecutable())
    {
        ClientLog::instance().write(
            "Modal game input hook skipped: GTA SA 1.0 US signature was not present.");
        return true;
    }

    GameInputModule* expected{};
    if (!activeInstance_.compare_exchange_strong(expected, this) && expected != this)
    {
        active_.store(false);
        return false;
    }

    padHookInstalled_ = installPadHook();
    cursorHookInstalled_ = installCursorHook();
    if (!padHookInstalled_)
        ClientLog::instance().write("Modal CPad input hook could not be installed.");
    if (!cursorHookInstalled_)
        ClientLog::instance().write("Modal SetCursorPos import hook could not be installed.");

    if (!padHookInstalled_ || !cursorHookInstalled_)
    {
        uninstallPadHook();
        uninstallCursorHook();
        activeInstance_.store(nullptr);
        active_.store(false);
        return false;
    }

    ClientLog::instance().write(
        "Modal game input ownership active: CPad neutralize and cursor-warp guard installed.");
    return true;
}

void GameInputModule::stop() noexcept
{
    if (!active_.exchange(false) && !padHookInstalled_ && !cursorHookInstalled_)
        return;

    uninstallPadHook();
    uninstallCursorHook();
    GameInputModule* expected = this;
    static_cast<void>(activeInstance_.compare_exchange_strong(expected, nullptr));
    inputBlockWasActive_ = false;
    waitForModalButtonRelease_ = false;
    transitionFlushFrames_ = 0;
    executable_ = nullptr;
}

bool GameInputModule::supportsExecutable() const
{
    if (!executable_ || !diskImageHasUpdatePadsSignature() ||
        !imageContainsRva(executable_, kUpdatePadsRva, kUpdatePadsPatchSize))
    {
        return false;
    }

    std::array<std::byte, kGtaSa10UsUpdatePadsSignature.size()> bytes{};
    SIZE_T bytesRead{};
    const auto* address = reinterpret_cast<const std::byte*>(executable_) + kUpdatePadsRva;
    if (!ReadProcessMemory(GetCurrentProcess(), address, bytes.data(), bytes.size(), &bytesRead) ||
        bytesRead != bytes.size())
    {
        return false;
    }

    if (bytes == kGtaSa10UsUpdatePadsSignature)
        return true;
    if (bytes[0] != std::byte{0xE9})
        return false;

    std::int32_t displacement{};
    std::memcpy(&displacement, bytes.data() + 1, sizeof(displacement));
    return executableAddress(address + 5 + displacement);
}

bool GameInputModule::diskImageHasUpdatePadsSignature() const
{
    std::array<wchar_t, 32768> path{};
    const DWORD pathLength =
        GetModuleFileNameW(executable_, path.data(), static_cast<DWORD>(path.size()));
    if (pathLength == 0 || pathLength >= path.size())
        return false;

    IMAGE_DOS_HEADER dos{};
    if (!readValue(executable_, dos) || dos.e_magic != IMAGE_DOS_SIGNATURE || dos.e_lfanew <= 0)
        return false;

    IMAGE_NT_HEADERS32 headers{};
    auto* base = reinterpret_cast<const std::byte*>(executable_);
    if (!readValue(base + dos.e_lfanew, headers) || headers.Signature != IMAGE_NT_SIGNATURE ||
        headers.OptionalHeader.Magic != IMAGE_NT_OPTIONAL_HDR32_MAGIC)
    {
        return false;
    }

    const auto* firstSection = reinterpret_cast<const IMAGE_SECTION_HEADER*>(
        base + dos.e_lfanew + sizeof(DWORD) + sizeof(IMAGE_FILE_HEADER) +
        headers.FileHeader.SizeOfOptionalHeader);
    std::vector<IMAGE_SECTION_HEADER> sections(headers.FileHeader.NumberOfSections);
    SIZE_T sectionBytes{};
    if (sections.empty() ||
        !ReadProcessMemory(GetCurrentProcess(), firstSection, sections.data(),
                           sections.size() * sizeof(IMAGE_SECTION_HEADER), &sectionBytes) ||
        sectionBytes != sections.size() * sizeof(IMAGE_SECTION_HEADER))
    {
        return false;
    }

    DWORD fileOffset{};
    bool found{};
    for (const IMAGE_SECTION_HEADER& section : sections)
    {
        const std::uint32_t sectionSize =
            std::max(section.Misc.VirtualSize, section.SizeOfRawData);
        if (kUpdatePadsRva >= section.VirtualAddress &&
            kUpdatePadsRva + kGtaSa10UsUpdatePadsSignature.size() <=
                static_cast<std::uintptr_t>(section.VirtualAddress) + sectionSize)
        {
            const std::uintptr_t offset =
                section.PointerToRawData + (kUpdatePadsRva - section.VirtualAddress);
            if (offset <= MAXDWORD)
            {
                fileOffset = static_cast<DWORD>(offset);
                found = true;
            }
            break;
        }
    }
    if (!found)
        return false;

    HANDLE file =
        CreateFileW(path.data(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                    nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE)
        return false;

    LARGE_INTEGER position{};
    position.QuadPart = fileOffset;
    std::array<std::byte, kGtaSa10UsUpdatePadsSignature.size()> bytes{};
    DWORD bytesRead{};
    const bool read =
        SetFilePointerEx(file, position, nullptr, FILE_BEGIN) &&
        ReadFile(file, bytes.data(), static_cast<DWORD>(bytes.size()), &bytesRead, nullptr);
    CloseHandle(file);
    return read && bytesRead == bytes.size() && bytes == kGtaSa10UsUpdatePadsSignature;
}

bool GameInputModule::installPadHook()
{
    updatePadsAddress_ = reinterpret_cast<std::byte*>(executable_) + kUpdatePadsRva;
    std::memcpy(originalUpdatePadsBytes_.data(), updatePadsAddress_, kUpdatePadsPatchSize);
    if (std::equal(kGtaSa10UsUpdatePadsSignature.begin(),
                   kGtaSa10UsUpdatePadsSignature.end(), originalUpdatePadsBytes_.begin()))
    {
        installedUpdatePadsPatchSize_ = kOriginalUpdatePadsPatchSize;
        const std::size_t trampolineSize = kOriginalUpdatePadsPatchSize;
        updatePadsTrampoline_ =
            VirtualAlloc(nullptr, trampolineSize, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE);
        if (!updatePadsTrampoline_)
            return false;

        auto* trampoline = static_cast<std::byte*>(updatePadsTrampoline_);
        trampoline[0] = originalUpdatePadsBytes_[0];
        trampoline[1] = originalUpdatePadsBytes_[1];
        trampoline[2] = std::byte{0xE9};
        std::int32_t originalBranchDisplacement{};
        std::memcpy(&originalBranchDisplacement, originalUpdatePadsBytes_.data() + 3,
                    sizeof(originalBranchDisplacement));
        auto* originalBranchTarget =
            updatePadsAddress_ + kOriginalUpdatePadsPatchSize + originalBranchDisplacement;
        const auto trampolineDisplacement =
            static_cast<std::int32_t>(originalBranchTarget - (trampoline + trampolineSize));
        std::memcpy(trampoline + 3, &trampolineDisplacement, sizeof(trampolineDisplacement));
        originalUpdatePads_ = reinterpret_cast<UpdatePadsFunction>(updatePadsTrampoline_);
    }
    else if (originalUpdatePadsBytes_[0] == std::byte{0xE9})
    {
        installedUpdatePadsPatchSize_ = 5;
        std::int32_t chainedDisplacement{};
        std::memcpy(&chainedDisplacement, originalUpdatePadsBytes_.data() + 1,
                    sizeof(chainedDisplacement));
        auto* chainedTarget = updatePadsAddress_ + 5 + chainedDisplacement;
        if (!executableAddress(chainedTarget))
            return false;
        originalUpdatePads_ = reinterpret_cast<UpdatePadsFunction>(chainedTarget);
        ClientLog::instance().write(
            "Modal CPad input hook chained after an existing UpdatePads detour.");
    }
    else
    {
        return false;
    }

    patchedUpdatePadsBytes_.fill(std::byte{0x90});
    patchedUpdatePadsBytes_[0] = std::byte{0xE9};
    const auto hookAddress = reinterpret_cast<std::byte*>(&hookUpdatePads);
    const auto hookDisplacement =
        static_cast<std::int32_t>(hookAddress - (updatePadsAddress_ + 5));
    std::memcpy(patchedUpdatePadsBytes_.data() + 1, &hookDisplacement,
                sizeof(hookDisplacement));
    if (!writeMemory(updatePadsAddress_, patchedUpdatePadsBytes_.data(),
                     installedUpdatePadsPatchSize_))
    {
        if (updatePadsTrampoline_)
            VirtualFree(updatePadsTrampoline_, 0, MEM_RELEASE);
        updatePadsTrampoline_ = nullptr;
        updatePadsAddress_ = nullptr;
        originalUpdatePads_ = nullptr;
        installedUpdatePadsPatchSize_ = 0;
        return false;
    }

    return true;
}

void GameInputModule::uninstallPadHook() noexcept
{
    if (padHookInstalled_ && updatePadsAddress_)
    {
        std::array<std::byte, kUpdatePadsPatchSize> current{};
        SIZE_T bytesRead{};
        if (ReadProcessMemory(GetCurrentProcess(), updatePadsAddress_, current.data(),
                              installedUpdatePadsPatchSize_, &bytesRead) &&
            bytesRead == installedUpdatePadsPatchSize_ &&
            std::equal(current.begin(), current.begin() + installedUpdatePadsPatchSize_,
                       patchedUpdatePadsBytes_.begin()))
        {
            static_cast<void>(writeMemory(updatePadsAddress_, originalUpdatePadsBytes_.data(),
                                          installedUpdatePadsPatchSize_));
        }
    }

    padHookInstalled_ = false;
    originalUpdatePads_ = nullptr;
    updatePadsAddress_ = nullptr;
    installedUpdatePadsPatchSize_ = 0;
    if (updatePadsTrampoline_)
    {
        VirtualFree(updatePadsTrampoline_, 0, MEM_RELEASE);
        updatePadsTrampoline_ = nullptr;
    }
}

bool GameInputModule::installCursorHook()
{
    cursorIatSlot_ =
        findImportSlot<SetCursorPosFunction>(executable_, "USER32.dll", "SetCursorPos");
    if (!cursorIatSlot_ || !readValue(cursorIatSlot_, originalSetCursorPos_) ||
        !originalSetCursorPos_)
    {
        cursorIatSlot_ = nullptr;
        return false;
    }

    const SetCursorPosFunction replacement = &hookSetCursorPos;
    if (!writeMemory(cursorIatSlot_, &replacement, sizeof(replacement)))
    {
        cursorIatSlot_ = nullptr;
        originalSetCursorPos_ = nullptr;
        return false;
    }
    return true;
}

void GameInputModule::uninstallCursorHook() noexcept
{
    if (cursorHookInstalled_ && cursorIatSlot_)
    {
        SetCursorPosFunction current{};
        if (readValue(cursorIatSlot_, current) && current == &hookSetCursorPos)
            static_cast<void>(
                writeMemory(cursorIatSlot_, &originalSetCursorPos_, sizeof(originalSetCursorPos_)));
    }

    cursorHookInstalled_ = false;
    cursorIatSlot_ = nullptr;
    originalSetCursorPos_ = nullptr;
}

void GameInputModule::afterPadUpdate() noexcept
{
    const bool active = shouldBlockGameInput();
    if (active != inputBlockWasActive_)
    {
        inputBlockWasActive_ = active;
        transitionFlushFrames_ = kTransitionFlushFrames;
        waitForModalButtonRelease_ = !active;
        ClientLog::instance().write(active ? "Modal game input blocked."
                                           : "Modal game input release guard waiting for neutral "
                                             "buttons and transition flush.");
    }

    if (active)
    {
        waitForModalButtonRelease_ = false;
        clearInputFrame();
        return;
    }

    if (waitForModalButtonRelease_)
    {
        clearInputFrame();
        if (!modalButtonsReleased())
        {
            transitionFlushFrames_ = kTransitionFlushFrames;
            return;
        }
        waitForModalButtonRelease_ = false;
    }

    if (transitionFlushFrames_ > 0)
    {
        clearInputFrame();
        --transitionFlushFrames_;
    }
}

bool GameInputModule::modalButtonsReleased() const noexcept
{
    constexpr std::array keys{VK_ESCAPE, VK_LBUTTON, VK_RBUTTON, VK_MENU, VK_F10};
    return std::all_of(keys.begin(), keys.end(),
                       [](int key) { return (GetAsyncKeyState(key) & 0x8000) == 0; });
}

bool GameInputModule::shouldBlockGameInput() const noexcept
{
    return transport_.isTargetMenuOpen() || rmlUi_.isInputCaptured();
}

void GameInputModule::clearInputFrame() noexcept
{
    auto* executable = reinterpret_cast<std::byte*>(executable_);
    if (!executable)
        return;

    __try
    {
        const auto getPad = reinterpret_cast<GetPadFunction>(executable + kGetPadRva);
        const auto padClear = reinterpret_cast<PadClearFunction>(executable + kPadClearRva);
        for (unsigned index = 0; index < kGtaPadCount; ++index)
        {
            void* pad = getPad(static_cast<int>(index));
            if (pad && readableAddress(pad, kGtaPadStride))
                padClear(pad, true, true);

            const std::uintptr_t padRva = kGtaPadBaseRva + (kGtaPadStride * index);
            for (const std::size_t offset : kControllerStateOffsets)
                zeroRange(executable, padRva + offset, kControllerStateSize);
            zeroRange(executable, padRva + kSteeringBufferOffset, 10 * sizeof(short));
            zeroRange(executable, padRva + kDrunkDrivingBufferUsedOffset, sizeof(int));
        }

        zeroRange(executable, kGtaOldKeyStateRva, kKeyboardStateSize);
        zeroRange(executable, kGtaNewKeyStateRva, kKeyboardStateSize);
        zeroRange(executable, kGtaPcTempMouseStateRva, kMouseStateSize);
        zeroRange(executable, kGtaNewMouseStateRva, kMouseStateSize);
        zeroRange(executable, kGtaOldMouseStateRva, kMouseStateSize);
        reinterpret_cast<ClearMouseHistoryFunction>(executable + kClearMouseHistoryRva)();
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
    }
}

void __cdecl GameInputModule::hookUpdatePads()
{
    GameInputModule* instance = activeInstance_.load();
    if (!instance || !instance->originalUpdatePads_)
        return;

    instance->originalUpdatePads_();
    if (instance->active_.load())
        instance->afterPadUpdate();
}

BOOL WINAPI GameInputModule::hookSetCursorPos(int x, int y)
{
    GameInputModule* instance = activeInstance_.load();
    if (instance && instance->active_.load() && instance->shouldBlockGameInput())
        return TRUE;
    return instance && instance->originalSetCursorPos_ ? instance->originalSetCursorPos_(x, y)
                                                      : FALSE;
}
} // namespace omp_plus::client
