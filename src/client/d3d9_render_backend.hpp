#pragma once

#include "openmp_plus/runtime.hpp"

#include <Windows.h>
#include <d3d9.h>

#include <array>
#include <atomic>
#include <cstdint>
#include <functional>
#include <mutex>
#include <string_view>
#include <thread>

namespace omp_plus::client
{
class D3D9RenderBackend final : public Module
{
  public:
    struct FrameContext
    {
        IDirect3DDevice9& device;
        HWND window{};
        std::uint32_t width{};
        std::uint32_t height{};
        std::uint64_t frameIndex{};
    };

    struct Callbacks
    {
        std::function<void(const FrameContext&)> render;
        std::function<void(IDirect3DDevice9&)> deviceLost;
        std::function<void(IDirect3DDevice9&)> deviceReset;
    };

    struct Snapshot
    {
        bool active{};
        bool attached{};
        std::uint32_t width{};
        std::uint32_t height{};
        std::uint64_t frames{};
        std::uint64_t resets{};
        std::uint64_t offscreenTargetsSkipped{};
    };

    D3D9RenderBackend() = default;
    ~D3D9RenderBackend() override;

    [[nodiscard]] std::string_view name() const override;
    [[nodiscard]] bool start() override;
    void stop() noexcept override;
    void requestStop() noexcept;

    void setCallbacks(Callbacks callbacks);
    [[nodiscard]] Snapshot snapshot() const;

  private:
    using ResetFunction = HRESULT(STDMETHODCALLTYPE*)(IDirect3DDevice9*, D3DPRESENT_PARAMETERS*);
    using PresentFunction = HRESULT(STDMETHODCALLTYPE*)(IDirect3DDevice9*, const RECT*, const RECT*,
                                                        HWND, const RGNDATA*);
    using EndSceneFunction = HRESULT(STDMETHODCALLTYPE*)(IDirect3DDevice9*);

    static constexpr std::size_t kDeviceVtableMethods = 119;
    static constexpr std::size_t kResetVtableIndex = 16;
    static constexpr std::size_t kPresentVtableIndex = 17;
    static constexpr std::size_t kEndSceneVtableIndex = 42;

    void run(std::stop_token stopToken);
    [[nodiscard]] IDirect3DDevice9* findGameDevice() const;
    [[nodiscard]] bool install(IDirect3DDevice9& device);
    void uninstall() noexcept;
    void dispatchFrame(IDirect3DDevice9& device);
    void dispatchDeviceLost(IDirect3DDevice9& device);
    void dispatchDeviceReset(IDirect3DDevice9& device);
    void updateDeviceMetrics(IDirect3DDevice9& device);
    void logCallbackFailure();

    [[nodiscard]] HRESULT onReset(IDirect3DDevice9& device, D3DPRESENT_PARAMETERS* parameters);
    [[nodiscard]] HRESULT onPresent(IDirect3DDevice9& device, const RECT* source,
                                    const RECT* destination, HWND window,
                                    const RGNDATA* dirtyRegion);
    [[nodiscard]] HRESULT onEndScene(IDirect3DDevice9& device);

    static HRESULT STDMETHODCALLTYPE hookReset(IDirect3DDevice9* device,
                                               D3DPRESENT_PARAMETERS* parameters);
    static HRESULT STDMETHODCALLTYPE hookPresent(IDirect3DDevice9* device, const RECT* source,
                                                 const RECT* destination, HWND window,
                                                 const RGNDATA* dirtyRegion);
    static HRESULT STDMETHODCALLTYPE hookEndScene(IDirect3DDevice9* device);

    static std::atomic<D3D9RenderBackend*> activeInstance_;

    std::jthread worker_;
    std::atomic_bool active_{false};
    std::atomic_bool attached_{false};
    std::atomic_bool renderedSincePresent_{false};
    std::atomic_bool firstFrameLogged_{false};
    std::atomic_bool firstOffscreenTargetLogged_{false};
    std::atomic_bool callbackFailureLogged_{false};
    std::atomic_uint32_t width_{};
    std::atomic_uint32_t height_{};
    std::atomic_uint64_t frames_{};
    std::atomic_uint64_t resets_{};
    std::atomic_uint64_t offscreenTargetsSkipped_{};
    std::atomic<HWND> window_{};
    mutable std::mutex callbackMutex_;
    Callbacks callbacks_;
    IDirect3DDevice9* device_{};
    void** originalVtable_{};
    std::array<void*, kDeviceVtableMethods> patchedVtable_{};
    ResetFunction originalReset_{};
    PresentFunction originalPresent_{};
    EndSceneFunction originalEndScene_{};
};
} // namespace omp_plus::client
