#include "gta_ui_state.hpp"

#include <Windows.h>

#include <cstddef>
#include <cstdint>

namespace omp_plus::client
{
namespace
{
constexpr std::uintptr_t kPlayerPedPointerRva = 0x76F5F0;
constexpr std::uintptr_t kHudVisibleRva = 0x6444A0;
constexpr std::uintptr_t kMainMenuRva = 0x7A6831;
constexpr std::uintptr_t kPausedRva = 0x77CB49;
constexpr std::uintptr_t kFrontEndMenuRva = 0x7A67A4;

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

template <typename Value> bool readValue(const void* address, Value& value)
{
    SIZE_T bytesRead{};
    return readableAddress(address, sizeof(Value)) &&
           ReadProcessMemory(GetCurrentProcess(), address, &value, sizeof(Value), &bytesRead) &&
           bytesRead == sizeof(Value);
}

template <typename Value>
bool readRva(const std::byte* executableBase, std::uintptr_t rva, Value& value)
{
    return executableBase &&
           readValue(executableBase + static_cast<std::size_t>(rva), value);
}
} // namespace

GtaUiState readGtaUiState()
{
    const auto* executableBase =
        reinterpret_cast<const std::byte*>(GetModuleHandleW(nullptr));
    std::uint32_t playerPed{};
    std::uint8_t hudVisible{};
    std::uint8_t mainMenu{};
    std::uint8_t paused{};
    std::uint8_t frontEndMenu{};

    GtaUiState state;
    state.readable = readRva(executableBase, kPlayerPedPointerRva, playerPed) &&
                     readRva(executableBase, kHudVisibleRva, hudVisible) &&
                     readRva(executableBase, kMainMenuRva, mainMenu) &&
                     readRva(executableBase, kPausedRva, paused) &&
                     readRva(executableBase, kFrontEndMenuRva, frontEndMenu);
    if (!state.readable)
        return state;

    state.worldReady =
        playerPed != 0 && readableAddress(reinterpret_cast<const void*>(playerPed), 1);
    state.hudVisible = hudVisible != 0;
    state.mainMenu = mainMenu != 0;
    state.paused = paused != 0;
    state.frontEndMenu = frontEndMenu != 0;
    return state;
}
} // namespace omp_plus::client
