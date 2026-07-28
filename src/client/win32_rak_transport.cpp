#include "win32_rak_transport.hpp"

#include "client_log.hpp"
#include "openmp_plus/protocol.hpp"

#include <algorithm>
#include <sstream>

namespace omp_plus::client
{
namespace
{
constexpr std::size_t kMinimumVtableMethods = 28;
constexpr std::size_t kMaximumQueuedFrames = 128;
constexpr int kHighPriority = 1;
constexpr int kReliableOrdered = 3;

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

bool executableProtection(DWORD protection)
{
    if ((protection & (PAGE_NOACCESS | PAGE_GUARD)) != 0)
        return false;

    switch (protection & 0xFFU)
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
} // namespace

std::atomic<Win32RakTransport*> Win32RakTransport::active_{};

Win32RakTransport::~Win32RakTransport()
{
    stop();
}

TransportSnapshot Win32RakTransport::refresh()
{
    const HMODULE module = GetModuleHandleW(L"samp.dll");
    if (!module)
    {
        detach();
        profile_ = nullptr;
        return {};
    }

    const std::uintptr_t base = reinterpret_cast<std::uintptr_t>(module);
    const SampProfile* resolvedProfile = findSampProfile(imageEntryPoint(base));
    if (!resolvedProfile)
    {
        detach();
        profile_ = nullptr;
        return {};
    }
    profile_ = resolvedProfile;

    std::uintptr_t sampInfo{};
    std::uintptr_t clientAddress{};
    if (!readPointer(base + profile_->sampInfoOffset, sampInfo) ||
        !readPointer(sampInfo + profile_->rakClientOffset, clientAddress) ||
        !validateObject(clientAddress, kMinimumVtableMethods))
    {
        detach();
        return {.available = true,
                .connected = false,
                .generation = generation_,
                .profile = profile_->name};
    }

    auto* resolvedClient = reinterpret_cast<RakClientInterface*>(clientAddress);
    if (resolvedClient != client_)
    {
        detach();
        client_ = resolvedClient;
        active_.store(this);
        client_->RegisterAsRemoteProcedureCall(&rpcId_, &Win32RakTransport::onRpc);
        registered_ = true;

        std::ostringstream message;
        message << "RPC " << rpcId_ << " registered through " << profile_->name << '.';
        ClientLog::instance().write(message.str());
    }

    const bool nowConnected = client_->IsConnected();
    if (nowConnected && !connected_)
    {
        ++generation_;
        ClientLog::instance().write("Existing game connection attached.");
    }
    else if (!nowConnected && connected_)
    {
        ClientLog::instance().write("Game connection disconnected.");
    }
    connected_ = nowConnected;

    return {.available = true,
            .connected = connected_,
            .generation = generation_,
            .profile = profile_->name};
}

bool Win32RakTransport::send(std::span<const std::uint8_t> frame)
{
    if (!client_ || !connected_ || frame.empty() || frame.size() > protocol::kMaximumFrameBytes ||
        !validateObject(reinterpret_cast<std::uintptr_t>(client_), kMinimumVtableMethods))
    {
        return false;
    }

    BorrowedBitStream bitStream{
        .numberOfBitsUsed = static_cast<unsigned int>(frame.size() * 8U),
        .numberOfBitsAllocated = static_cast<unsigned int>(frame.size() * 8U),
        .readOffset = 0,
        .data = const_cast<unsigned char*>(frame.data()),
        .copyData = false,
    };

    if (!firstSendLogged_)
        ClientLog::instance().write("Sending first frame through BitStream RPC vtable slot 26.");

    const bool sent =
        client_->RPCBitStream(&rpcId_, &bitStream, kHighPriority, kReliableOrdered, 0, false);
    if (!firstSendLogged_)
    {
        ClientLog::instance().write(sent ? "First BitStream RPC send completed."
                                         : "First BitStream RPC send returned failure.");
        firstSendLogged_ = true;
    }
    return sent;
}

bool Win32RakTransport::receive(std::vector<std::uint8_t>& frame)
{
    std::lock_guard lock(queueMutex_);
    if (queue_.empty())
        return false;

    frame = std::move(queue_.front());
    queue_.pop_front();
    return true;
}

void Win32RakTransport::stop() noexcept
{
    detach();
    profile_ = nullptr;
    generation_ = 0;
    std::lock_guard lock(queueMutex_);
    queue_.clear();
}

bool Win32RakTransport::isTextInputActive() const
{
    const HMODULE module = GetModuleHandleW(L"samp.dll");
    if (!module || !profile_)
        return false;

    const std::uintptr_t base = reinterpret_cast<std::uintptr_t>(module);
    std::uintptr_t inputInfo{};
    std::uintptr_t editBox{};
    if (!readPointer(base + profile_->chatInputInfoOffset, inputInfo) ||
        !readPointer(inputInfo + 0x8U, editBox) || !canRead(editBox + 0x4U, 1))
    {
        return false;
    }
    return *reinterpret_cast<const std::uint8_t*>(editBox + 0x4U) != 0;
}

bool Win32RakTransport::isGameFocused()
{
    const HWND foreground = GetForegroundWindow();
    if (!foreground)
        return false;

    DWORD processId{};
    GetWindowThreadProcessId(foreground, &processId);
    return processId == GetCurrentProcessId();
}

void __cdecl Win32RakTransport::onRpc(RpcParameters* parameters)
{
    Win32RakTransport* transport = active_.load();
    if (transport && parameters)
        transport->enqueue(*parameters);
}

void Win32RakTransport::enqueue(RpcParameters& parameters)
{
    if (!parameters.input || parameters.numberOfBitsOfData == 0 ||
        parameters.numberOfBitsOfData % 8U != 0)
    {
        return;
    }

    const std::size_t bytes = parameters.numberOfBitsOfData / 8U;
    if (bytes > protocol::kMaximumFrameBytes)
        return;

    std::vector<std::uint8_t> frame(parameters.input, parameters.input + bytes);
    std::lock_guard lock(queueMutex_);
    if (queue_.size() >= kMaximumQueuedFrames)
        queue_.pop_front();
    queue_.push_back(std::move(frame));
}

void Win32RakTransport::detach() noexcept
{
    if (client_ && registered_ &&
        validateObject(reinterpret_cast<std::uintptr_t>(client_), kMinimumVtableMethods))
    {
        client_->UnregisterAsRemoteProcedureCall(&rpcId_);
    }

    Win32RakTransport* expected = this;
    active_.compare_exchange_strong(expected, nullptr);
    client_ = nullptr;
    connected_ = false;
    registered_ = false;
    firstSendLogged_ = false;
}

std::uint32_t Win32RakTransport::imageEntryPoint(std::uintptr_t base)
{
    if (!base || !canRead(base, sizeof(IMAGE_DOS_HEADER)))
        return 0;

    const auto* dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(base);
    if (dos->e_magic != IMAGE_DOS_SIGNATURE || dos->e_lfanew <= 0)
        return 0;

    const std::uintptr_t ntAddress = base + static_cast<std::uintptr_t>(dos->e_lfanew);
    if (!canRead(ntAddress, sizeof(IMAGE_NT_HEADERS)))
        return 0;

    const auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS*>(ntAddress);
    if (nt->Signature != IMAGE_NT_SIGNATURE)
        return 0;
    return nt->OptionalHeader.AddressOfEntryPoint;
}

bool Win32RakTransport::canRead(std::uintptr_t address, std::size_t size)
{
    if (!address || size == 0)
        return false;

    std::uintptr_t cursor = address;
    std::size_t remaining = size;
    while (remaining > 0)
    {
        MEMORY_BASIC_INFORMATION memory{};
        if (!VirtualQuery(reinterpret_cast<LPCVOID>(cursor), &memory, sizeof(memory)) ||
            memory.State != MEM_COMMIT || !readableProtection(memory.Protect))
        {
            return false;
        }

        const std::uintptr_t regionEnd =
            reinterpret_cast<std::uintptr_t>(memory.BaseAddress) + memory.RegionSize;
        if (regionEnd <= cursor)
            return false;

        const std::size_t readable = static_cast<std::size_t>(regionEnd - cursor);
        if (readable >= remaining)
            return true;

        cursor += readable;
        remaining -= readable;
    }
    return true;
}

bool Win32RakTransport::readPointer(std::uintptr_t address, std::uintptr_t& value)
{
    if (!canRead(address, sizeof(void*)))
        return false;

    value = *reinterpret_cast<const std::uintptr_t*>(address);
    return value != 0;
}

bool Win32RakTransport::executable(std::uintptr_t address)
{
    if (!address)
        return false;

    MEMORY_BASIC_INFORMATION memory{};
    return VirtualQuery(reinterpret_cast<LPCVOID>(address), &memory, sizeof(memory)) != 0 &&
           memory.State == MEM_COMMIT && executableProtection(memory.Protect);
}

bool Win32RakTransport::validateObject(std::uintptr_t address, std::size_t methods)
{
    std::uintptr_t vtable{};
    if (!readPointer(address, vtable) || !canRead(vtable, methods * sizeof(void*)))
        return false;

    for (std::size_t index = 0; index < methods; ++index)
    {
        std::uintptr_t method{};
        if (!readPointer(vtable + index * sizeof(void*), method) || !executable(method))
            return false;
    }
    return true;
}
} // namespace omp_plus::client
