#pragma once

#include "d3d9_render_backend.hpp"
#include "openmp_plus/runtime.hpp"
#include "rmlui_d3d9_renderer.hpp"
#include "rmlui_interfaces.hpp"

#include <Windows.h>

#include <RmlUi/Core/Types.h>

#include <atomic>
#include <cstdint>
#include <mutex>
#include <string_view>

namespace Rml
{
class Context;
class ElementDocument;
} // namespace Rml

namespace omp_plus::client
{
class TransportModule;

class RmlUiRuntime final : public Module
{
  public:
    struct Snapshot
    {
        bool active{};
        bool initialized{};
        bool documentLoaded{};
        bool visible{};
        std::uint64_t frames{};
        std::uint64_t drawCalls{};
    };

    RmlUiRuntime(D3D9RenderBackend& renderBackend, TransportModule& transport, HMODULE module);
    ~RmlUiRuntime() override;

    [[nodiscard]] std::string_view name() const override;
    [[nodiscard]] bool start() override;
    void stop() noexcept override;
    void requestStop() noexcept;

    [[nodiscard]] Snapshot snapshot() const;

  private:
    [[nodiscard]] bool initialize(const D3D9RenderBackend::FrameContext& frame);
    void shutdown() noexcept;
    void onFrame(const D3D9RenderBackend::FrameContext& frame);
    void onDeviceLost(IDirect3DDevice9& device);
    void onDeviceReset(IDirect3DDevice9& device);
    void updateVisibility(bool visible);

    D3D9RenderBackend& renderBackend_;
    TransportModule& transport_;
    RmlUiD3D9Renderer renderer_;
    RmlUiSystemInterface systemInterface_;
    RmlUiFileInterface fileInterface_;
    mutable std::mutex mutex_;
    Rml::Context* context_{};
    Rml::ElementDocument* foundationDocument_{};
    std::atomic_bool active_{false};
    std::atomic_bool initialized_{false};
    std::atomic_bool documentLoaded_{false};
    std::atomic_bool visible_{false};
    std::atomic_bool visibilityLogged_{false};
    std::atomic_bool failed_{false};
    std::atomic_bool firstGeometryLogged_{false};
    std::atomic_uint64_t frames_{};
};
} // namespace omp_plus::client
