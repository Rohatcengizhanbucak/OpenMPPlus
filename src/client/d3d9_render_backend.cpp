#include "d3d9_render_backend.hpp"

#include "client_log.hpp"

#include <chrono>
#include <cstring>
#include <sstream>
#include <utility>

namespace omp_plus::client
{
namespace
{
constexpr std::uintptr_t kGtaSa10UsDevicePointerRva = 0x897C28;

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
    return VirtualQuery(address, &memory, sizeof(memory)) == sizeof(memory) &&
           memory.State == MEM_COMMIT && executableProtection(memory.Protect);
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

struct RenderSurfaceState
{
    bool valid{};
    bool backBufferActive{};
    UINT targetWidth{};
    UINT targetHeight{};
    UINT backBufferWidth{};
    UINT backBufferHeight{};
};

bool sameComObject(IUnknown& first, IUnknown& second)
{
    IUnknown* firstIdentity{};
    IUnknown* secondIdentity{};
    const HRESULT firstResult =
        first.QueryInterface(__uuidof(IUnknown), reinterpret_cast<void**>(&firstIdentity));
    const HRESULT secondResult =
        second.QueryInterface(__uuidof(IUnknown), reinterpret_cast<void**>(&secondIdentity));
    const bool same =
        SUCCEEDED(firstResult) && SUCCEEDED(secondResult) && firstIdentity == secondIdentity;
    if (firstIdentity)
        firstIdentity->Release();
    if (secondIdentity)
        secondIdentity->Release();
    return same;
}

RenderSurfaceState inspectRenderSurfaces(IDirect3DDevice9& device)
{
    IDirect3DSurface9* target{};
    IDirect3DSurface9* backBuffer{};
    RenderSurfaceState state;
    if (FAILED(device.GetRenderTarget(0, &target)) || !target ||
        FAILED(device.GetBackBuffer(0, 0, D3DBACKBUFFER_TYPE_MONO, &backBuffer)) || !backBuffer)
    {
        if (target)
            target->Release();
        if (backBuffer)
            backBuffer->Release();
        return state;
    }

    D3DSURFACE_DESC targetDescription{};
    D3DSURFACE_DESC backBufferDescription{};
    state.valid = SUCCEEDED(target->GetDesc(&targetDescription)) &&
                  SUCCEEDED(backBuffer->GetDesc(&backBufferDescription));
    state.backBufferActive = target == backBuffer || sameComObject(*target, *backBuffer);
    state.targetWidth = targetDescription.Width;
    state.targetHeight = targetDescription.Height;
    state.backBufferWidth = backBufferDescription.Width;
    state.backBufferHeight = backBufferDescription.Height;
    target->Release();
    backBuffer->Release();
    return state;
}
} // namespace

std::atomic<D3D9RenderBackend*> D3D9RenderBackend::activeInstance_{};

D3D9RenderBackend::~D3D9RenderBackend()
{
    stop();
}

std::string_view D3D9RenderBackend::name() const
{
    return "d3d9_render";
}

bool D3D9RenderBackend::start()
{
    if (active_.exchange(true))
        return true;

    renderedSincePresent_.store(false);
    firstOffscreenTargetLogged_.store(false);
    offscreenTargetsSkipped_.store(0);
    try
    {
        worker_ = std::jthread([this](std::stop_token stopToken) { run(stopToken); });
        return true;
    }
    catch (...)
    {
        active_.store(false);
        return false;
    }
}

void D3D9RenderBackend::stop() noexcept
{
    requestStop();
    if (worker_.joinable())
        worker_.join();
    uninstall();
}

void D3D9RenderBackend::requestStop() noexcept
{
    active_.store(false);
    if (worker_.joinable())
        worker_.request_stop();
}

void D3D9RenderBackend::setCallbacks(Callbacks callbacks)
{
    std::lock_guard lock(callbackMutex_);
    callbacks_ = std::move(callbacks);
}

D3D9RenderBackend::Snapshot D3D9RenderBackend::snapshot() const
{
    return {.active = active_.load(),
            .attached = attached_.load(),
            .width = width_.load(),
            .height = height_.load(),
            .frames = frames_.load(),
            .resets = resets_.load(),
            .offscreenTargetsSkipped = offscreenTargetsSkipped_.load()};
}

void D3D9RenderBackend::run(std::stop_token stopToken)
{
    using namespace std::chrono_literals;

    ClientLog::instance().write("D3D9 render backend waiting for the GTA device.");
    while (!stopToken.stop_requested() && active_.load())
    {
        IDirect3DDevice9* candidate = findGameDevice();
        if (candidate && install(*candidate))
            break;
        std::this_thread::sleep_for(100ms);
    }

    while (!stopToken.stop_requested() && active_.load() && attached_.load())
    {
        void** currentVtable{};
        if (!readValue(device_, currentVtable) || currentVtable != patchedVtable_.data())
        {
            attached_.store(false);
            ClientLog::instance().write("D3D9 device hook was replaced externally; backend stopped "
                                        "without overwriting it.");
            break;
        }
        std::this_thread::sleep_for(250ms);
    }
}

IDirect3DDevice9* D3D9RenderBackend::findGameDevice() const
{
    const HMODULE executable = GetModuleHandleW(nullptr);
    if (!executable ||
        !imageContainsRva(executable, kGtaSa10UsDevicePointerRva, sizeof(IDirect3DDevice9*)))
    {
        return nullptr;
    }

    IDirect3DDevice9* device{};
    const auto address =
        reinterpret_cast<const std::byte*>(executable) + kGtaSa10UsDevicePointerRva;
    if (!readValue(address, device) || !device)
        return nullptr;

    void** vtable{};
    if (!readValue(device, vtable) ||
        !readableAddress(vtable, sizeof(void*) * kDeviceVtableMethods))
    {
        return nullptr;
    }

    return executableAddress(vtable[kResetVtableIndex]) &&
                   executableAddress(vtable[kPresentVtableIndex]) &&
                   executableAddress(vtable[kEndSceneVtableIndex])
               ? device
               : nullptr;
}

bool D3D9RenderBackend::install(IDirect3DDevice9& device)
{
    if (attached_.load())
        return true;

    D3D9RenderBackend* expected{};
    if (!activeInstance_.compare_exchange_strong(expected, this) && expected != this)
        return false;

    void** vtable{};
    if (!readValue(&device, vtable) ||
        !readableAddress(vtable, sizeof(void*) * patchedVtable_.size()))
    {
        return false;
    }

    SIZE_T bytesRead{};
    if (!ReadProcessMemory(GetCurrentProcess(), vtable, patchedVtable_.data(),
                           sizeof(void*) * patchedVtable_.size(), &bytesRead) ||
        bytesRead != sizeof(void*) * patchedVtable_.size())
    {
        return false;
    }

    originalReset_ = reinterpret_cast<ResetFunction>(vtable[kResetVtableIndex]);
    originalPresent_ = reinterpret_cast<PresentFunction>(vtable[kPresentVtableIndex]);
    originalEndScene_ = reinterpret_cast<EndSceneFunction>(vtable[kEndSceneVtableIndex]);
    if (!executableAddress(reinterpret_cast<const void*>(originalReset_)) ||
        !executableAddress(reinterpret_cast<const void*>(originalPresent_)) ||
        !executableAddress(reinterpret_cast<const void*>(originalEndScene_)))
    {
        return false;
    }

    patchedVtable_[kResetVtableIndex] = reinterpret_cast<void*>(&hookReset);
    patchedVtable_[kPresentVtableIndex] = reinterpret_cast<void*>(&hookPresent);
    patchedVtable_[kEndSceneVtableIndex] = reinterpret_cast<void*>(&hookEndScene);

    device_ = &device;
    originalVtable_ = vtable;
    attached_.store(true);
    void* previous = InterlockedCompareExchangePointer(reinterpret_cast<void* volatile*>(&device),
                                                       patchedVtable_.data(), originalVtable_);
    if (previous != originalVtable_)
    {
        attached_.store(false);
        device_ = nullptr;
        originalVtable_ = nullptr;
        return false;
    }

    updateDeviceMetrics(device);
    std::ostringstream message;
    message << "D3D9 render backend attached: " << width_.load() << 'x' << height_.load()
            << ", Reset=16 Present=17 EndScene=42.";
    ClientLog::instance().write(message.str());
    return true;
}

void D3D9RenderBackend::uninstall() noexcept
{
    IDirect3DDevice9* device = device_;
    void** originalVtable = originalVtable_;
    if (device && originalVtable)
    {
        void* previous = InterlockedCompareExchangePointer(
            reinterpret_cast<void* volatile*>(device), originalVtable, patchedVtable_.data());
        if (previous == patchedVtable_.data())
            ClientLog::instance().write("D3D9 render backend detached.");
    }

    attached_.store(false);
    renderedSincePresent_.store(false);
    device_ = nullptr;
    originalVtable_ = nullptr;
}

void D3D9RenderBackend::dispatchFrame(IDirect3DDevice9& device)
{
    if (renderedSincePresent_.load())
        return;

    const RenderSurfaceState surfaces = inspectRenderSurfaces(device);
    if (!surfaces.valid || !surfaces.backBufferActive)
    {
        offscreenTargetsSkipped_.fetch_add(1);
        if (!firstOffscreenTargetLogged_.exchange(true))
        {
            std::ostringstream message;
            message << "D3D9 ignored a non-backbuffer render target: active="
                    << surfaces.targetWidth << 'x' << surfaces.targetHeight
                    << " backbuffer=" << surfaces.backBufferWidth << 'x'
                    << surfaces.backBufferHeight << '.';
            ClientLog::instance().write(message.str());
        }
        return;
    }

    if (renderedSincePresent_.exchange(true))
        return;

    width_.store(surfaces.backBufferWidth);
    height_.store(surfaces.backBufferHeight);
    const std::uint64_t frameIndex = frames_.fetch_add(1) + 1;
    if (!firstFrameLogged_.exchange(true))
        ClientLog::instance().write("D3D9 render backend observed its first frame.");

    IDirect3DStateBlock9* stateBlock{};
    static_cast<void>(device.CreateStateBlock(D3DSBT_ALL, &stateBlock));
    try
    {
        std::lock_guard lock(callbackMutex_);
        if (callbacks_.render)
        {
            callbacks_.render({.device = device,
                               .window = window_.load(),
                               .width = width_.load(),
                               .height = height_.load(),
                               .frameIndex = frameIndex});
        }
    }
    catch (...)
    {
        logCallbackFailure();
    }

    if (stateBlock)
    {
        static_cast<void>(stateBlock->Apply());
        stateBlock->Release();
    }
}

void D3D9RenderBackend::dispatchDeviceLost(IDirect3DDevice9& device)
{
    try
    {
        std::lock_guard lock(callbackMutex_);
        if (callbacks_.deviceLost)
            callbacks_.deviceLost(device);
    }
    catch (...)
    {
        logCallbackFailure();
    }
}

void D3D9RenderBackend::dispatchDeviceReset(IDirect3DDevice9& device)
{
    updateDeviceMetrics(device);
    resets_.fetch_add(1);

    try
    {
        std::lock_guard lock(callbackMutex_);
        if (callbacks_.deviceReset)
            callbacks_.deviceReset(device);
    }
    catch (...)
    {
        logCallbackFailure();
    }
}

void D3D9RenderBackend::updateDeviceMetrics(IDirect3DDevice9& device)
{
    IDirect3DSurface9* backBuffer{};
    D3DSURFACE_DESC description{};
    if (SUCCEEDED(device.GetBackBuffer(0, 0, D3DBACKBUFFER_TYPE_MONO, &backBuffer)) && backBuffer)
    {
        if (SUCCEEDED(backBuffer->GetDesc(&description)))
        {
            width_.store(description.Width);
            height_.store(description.Height);
        }
        backBuffer->Release();
    }
    else
    {
        D3DVIEWPORT9 viewport{};
        if (SUCCEEDED(device.GetViewport(&viewport)))
        {
            width_.store(viewport.Width);
            height_.store(viewport.Height);
        }
    }

    D3DDEVICE_CREATION_PARAMETERS creation{};
    if (SUCCEEDED(device.GetCreationParameters(&creation)))
        window_.store(creation.hFocusWindow);
}

void D3D9RenderBackend::logCallbackFailure()
{
    if (!callbackFailureLogged_.exchange(true))
        ClientLog::instance().write(
            "D3D9 render callback threw; the game render state was restored.");
}

HRESULT D3D9RenderBackend::onReset(IDirect3DDevice9& device, D3DPRESENT_PARAMETERS* parameters)
{
    renderedSincePresent_.store(false);
    dispatchDeviceLost(device);
    const HRESULT result = originalReset_(&device, parameters);
    if (SUCCEEDED(result))
        dispatchDeviceReset(device);
    return result;
}

HRESULT D3D9RenderBackend::onPresent(IDirect3DDevice9& device, const RECT* source,
                                     const RECT* destination, HWND window,
                                     const RGNDATA* dirtyRegion)
{
    if (!renderedSincePresent_.load() && SUCCEEDED(device.BeginScene()))
    {
        dispatchFrame(device);
        static_cast<void>(originalEndScene_(&device));
    }

    const HRESULT result = originalPresent_(&device, source, destination, window, dirtyRegion);
    renderedSincePresent_.store(false);
    return result;
}

HRESULT D3D9RenderBackend::onEndScene(IDirect3DDevice9& device)
{
    dispatchFrame(device);
    return originalEndScene_(&device);
}

HRESULT STDMETHODCALLTYPE D3D9RenderBackend::hookReset(IDirect3DDevice9* device,
                                                       D3DPRESENT_PARAMETERS* parameters)
{
    D3D9RenderBackend* backend = activeInstance_.load();
    return backend && device ? backend->onReset(*device, parameters) : D3DERR_INVALIDCALL;
}

HRESULT STDMETHODCALLTYPE D3D9RenderBackend::hookPresent(IDirect3DDevice9* device,
                                                         const RECT* source,
                                                         const RECT* destination, HWND window,
                                                         const RGNDATA* dirtyRegion)
{
    D3D9RenderBackend* backend = activeInstance_.load();
    return backend && device ? backend->onPresent(*device, source, destination, window, dirtyRegion)
                             : D3DERR_INVALIDCALL;
}

HRESULT STDMETHODCALLTYPE D3D9RenderBackend::hookEndScene(IDirect3DDevice9* device)
{
    D3D9RenderBackend* backend = activeInstance_.load();
    return backend && device ? backend->onEndScene(*device) : D3DERR_INVALIDCALL;
}
} // namespace omp_plus::client
