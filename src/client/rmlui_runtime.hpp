#pragma once

#include "d3d9_render_backend.hpp"
#include "openmp_plus/document_controller.hpp"
#include "openmp_plus/runtime.hpp"
#include "openmp_plus/target_ui_model.hpp"
#include "openmp_plus/ui_debugger.hpp"
#include "openmp_plus/ui_localization.hpp"
#include "openmp_plus/ui_scaling.hpp"
#include "openmp_plus/vehicle_controller.hpp"
#include "rmlui_d3d9_renderer.hpp"
#include "rmlui_interfaces.hpp"
#include "samp_cursor_bridge.hpp"

#include <Windows.h>

#include <RmlUi/Core/DataModelHandle.h>
#include <RmlUi/Core/Types.h>

#include <atomic>
#include <cstdint>
#include <mutex>
#include <string>
#include <string_view>

namespace Rml
{
class Context;
class Element;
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
        bool dataModelBound{};
        bool visible{};
        bool debuggerRequested{};
        bool debuggerInitialized{};
        bool debuggerVisible{};
        bool inputCaptured{};
        std::uint64_t frames{};
        std::uint64_t drawCalls{};
        std::uint64_t modelUpdates{};
        std::uint64_t eventsQueued{};
        std::uint64_t eventsRejected{};
        float densityIndependentPixelRatio{1.0F};
        std::uint32_t safeLeft{};
        std::uint32_t safeTop{};
        std::uint32_t safeRight{};
        std::uint32_t safeBottom{};
    };

    RmlUiRuntime(D3D9RenderBackend& renderBackend, TransportModule& transport, HMODULE module);
    ~RmlUiRuntime() override;

    [[nodiscard]] std::string_view name() const override;
    [[nodiscard]] bool start() override;
    void stop() noexcept override;
    void requestStop() noexcept;

    [[nodiscard]] Snapshot snapshot() const;
    [[nodiscard]] bool isInputCaptured() const noexcept;

  private:
    [[nodiscard]] bool initialize(const D3D9RenderBackend::FrameContext& frame);
    [[nodiscard]] bool initializeDataModel();
    void shutdown() noexcept;
    void onFrame(const D3D9RenderBackend::FrameContext& frame);
    void onDeviceLost(IDirect3DDevice9& device);
    void onDeviceReset(IDirect3DDevice9& device);
    void updateVisibility(bool visible);
    void synchronizeDataModel();
    void updateViewportLayout(const D3D9RenderBackend::FrameContext& frame);
    void updateDeveloperDebugger(bool passiveUiVisible);
    void handleTargetSelection(const Rml::VariantList& arguments);
    void handleDocumentAction(const Rml::VariantList& arguments);
    void processModalInput(const D3D9RenderBackend::FrameContext& frame, bool enabled);
    void activateModalInput(const D3D9RenderBackend::FrameContext& frame);
    void releaseModalInput() noexcept;

    D3D9RenderBackend& renderBackend_;
    TransportModule& transport_;
    RmlUiD3D9Renderer renderer_;
    RmlUiSystemInterface systemInterface_;
    RmlUiFileInterface fileInterface_;
    SampCursorBridge sampCursorBridge_;
    mutable std::mutex mutex_;
    Rml::Context* context_{};
    Rml::ElementDocument* foundationDocument_{};
    Rml::Element* safeZoneElement_{};
    Rml::DataModelHandle dataModelHandle_;
    UiViewportLayout viewportLayout_;
    UiDebuggerState debuggerState_;
    TargetUiModel targetModel_;
    DocumentController::Snapshot documentModel_;
    VehicleController::Snapshot vehicleModel_;
    std::string localeTag_;
    std::string runtimeStatus_;
    std::string targetModifierKey_;
    std::string targetCloseHint_;
    std::atomic_bool active_{false};
    std::atomic_bool initialized_{false};
    std::atomic_bool documentLoaded_{false};
    std::atomic_bool dataModelBound_{false};
    std::atomic_bool visible_{false};
    bool debuggerRequested_{};
    bool vehicleLayoutLogged_{};
    std::atomic_bool debuggerInitialized_{false};
    std::atomic_bool debuggerVisible_{false};
    std::atomic_bool inputCaptured_{false};
    std::atomic_bool visibilityLogged_{false};
    std::atomic_bool failed_{false};
    std::atomic_bool firstGeometryLogged_{false};
    std::atomic_uint64_t frames_{};
    std::atomic_uint64_t modelUpdates_{};
    std::atomic_uint64_t eventsQueued_{};
    std::atomic_uint64_t eventsRejected_{};
    std::atomic<float> densityIndependentPixelRatio_{1.0F};
    std::atomic_uint32_t safeLeft_{};
    std::atomic_uint32_t safeTop_{};
    std::atomic_uint32_t safeRight_{};
    std::atomic_uint32_t safeBottom_{};
    bool viewportLayoutApplied_{};
    bool modalInputActive_{};
    bool leftMouseDown_{};
    int mouseX_{};
    int mouseY_{};
    int cursorShowAdjustments_{};
    HWND modalWindow_{};
    IDirect3DDevice9* modalDevice_{};
    bool d3dCursorOwned_{};
    RECT savedCursorClip_{};
    bool savedCursorClipValid_{};
};
} // namespace omp_plus::client
