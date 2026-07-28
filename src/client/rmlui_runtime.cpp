#include "rmlui_runtime.hpp"

#include "client_log.hpp"
#include "gta_ui_state.hpp"
#include "openmp_plus/asset_store.hpp"
#include "openmp_plus/ui_visibility.hpp"
#include "transport_module.hpp"

#include <RmlUi/Core.h>

#include <array>
#include <filesystem>
#include <sstream>

namespace omp_plus::client
{
namespace
{
constexpr std::string_view kContextName = "openmp-plus";

std::filesystem::path assetRoot(HMODULE module)
{
    std::array<wchar_t, 32768> path{};
    const DWORD length = GetModuleFileNameW(module, path.data(), static_cast<DWORD>(path.size()));
    if (length == 0 || length >= path.size())
        return {};

    return std::filesystem::path(path.data()).parent_path() / L"openmp-plus" / L"ui";
}
} // namespace

RmlUiRuntime::RmlUiRuntime(D3D9RenderBackend& renderBackend,
                           TransportModule& transport,
                           HMODULE module)
    : renderBackend_(renderBackend), transport_(transport),
      fileInterface_(AssetStore(assetRoot(module)))
{
}

RmlUiRuntime::~RmlUiRuntime()
{
    stop();
}

std::string_view RmlUiRuntime::name() const
{
    return "rmlui";
}

bool RmlUiRuntime::start()
{
    if (active_.exchange(true))
        return true;

    failed_.store(false);
    firstGeometryLogged_.store(false);
    visible_.store(false);
    visibilityLogged_.store(false);
    frames_.store(0);
    if (fileInterface_.root().empty())
    {
        active_.store(false);
        return false;
    }

    renderBackend_.setCallbacks(
        {.render = [this](const D3D9RenderBackend::FrameContext& frame) { onFrame(frame); },
         .deviceLost = [this](IDirect3DDevice9& device) { onDeviceLost(device); },
         .deviceReset = [this](IDirect3DDevice9& device) { onDeviceReset(device); }});

    std::ostringstream message;
    message << "RmlUi runtime waiting for the first frame; asset root="
            << fileInterface_.root().string() << '.';
    ClientLog::instance().write(message.str());
    return true;
}

void RmlUiRuntime::stop() noexcept
{
    requestStop();
    renderBackend_.setCallbacks({});
    std::lock_guard lock(mutex_);
    shutdown();
}

void RmlUiRuntime::requestStop() noexcept
{
    active_.store(false);
}

RmlUiRuntime::Snapshot RmlUiRuntime::snapshot() const
{
    return {.active = active_.load(),
            .initialized = initialized_.load(),
            .documentLoaded = documentLoaded_.load(),
            .visible = visible_.load(),
            .frames = frames_.load(),
            .drawCalls = renderer_.drawCalls()};
}

bool RmlUiRuntime::initialize(const D3D9RenderBackend::FrameContext& frame)
{
    renderer_.setDevice(frame.device);
    Rml::SetSystemInterface(&systemInterface_);
    Rml::SetRenderInterface(&renderer_);
    Rml::SetFileInterface(&fileInterface_);

    if (!Rml::Initialise())
    {
        ClientLog::instance().write("RmlUi core initialization failed.");
        return false;
    }

    if (!Rml::LoadFontFace("fonts/LatoLatin-Regular.ttf"))
    {
        ClientLog::instance().write("RmlUi could not load its packaged Lato font.");
        Rml::Shutdown();
        return false;
    }

    context_ = Rml::CreateContext(Rml::String(kContextName),
                                  {static_cast<int>(frame.width), static_cast<int>(frame.height)});
    if (!context_)
    {
        ClientLog::instance().write("RmlUi context creation failed.");
        Rml::Shutdown();
        return false;
    }

    foundationDocument_ = context_->LoadDocument("foundation.rml");
    if (!foundationDocument_)
    {
        ClientLog::instance().write("RmlUi foundation document could not be loaded.");
        static_cast<void>(Rml::RemoveContext(Rml::String(kContextName)));
        context_ = nullptr;
        Rml::Shutdown();
        return false;
    }

    initialized_.store(true);
    documentLoaded_.store(true);

    std::ostringstream message;
    message << "RmlUi " << Rml::GetVersion() << " initialized; foundation.rml loaded at "
            << frame.width << 'x' << frame.height << '.';
    ClientLog::instance().write(message.str());
    return true;
}

void RmlUiRuntime::shutdown() noexcept
{
    if (initialized_.load())
    {
        foundationDocument_ = nullptr;
        context_ = nullptr;
        static_cast<void>(Rml::RemoveContext(Rml::String(kContextName)));
        Rml::Shutdown();
        ClientLog::instance().write("RmlUi runtime stopped.");
    }

    initialized_.store(false);
    documentLoaded_.store(false);
    visible_.store(false);
    visibilityLogged_.store(false);
}

void RmlUiRuntime::onFrame(const D3D9RenderBackend::FrameContext& frame)
{
    if (!active_.load() || failed_.load())
        return;

    std::lock_guard lock(mutex_);
    if (!initialized_.load() && !initialize(frame))
    {
        failed_.store(true);
        return;
    }

    const GtaUiState game = readGtaUiState();
    const UiVisibilityInput visibility{
        .transportReady = transport_.isReady(),
        .gameStateReadable = game.readable,
        .worldReady = game.worldReady,
        .hudVisible = game.hudVisible,
        .mainMenu = game.mainMenu,
        .paused = game.paused,
        .frontEndMenu = game.frontEndMenu,
    };
    const bool shouldShow = shouldRenderPassiveUi(visibility);
    if (!visibilityLogged_.load() || shouldShow != visible_.load())
    {
        updateVisibility(shouldShow);

        std::ostringstream message;
        message << "RmlUi visibility: " << (shouldShow ? "visible" : "hidden")
                << " (transport=" << visibility.transportReady
                << " readable=" << visibility.gameStateReadable
                << " world=" << visibility.worldReady << " hud=" << visibility.hudVisible
                << " mainMenu=" << visibility.mainMenu << " paused=" << visibility.paused
                << " frontEndMenu=" << visibility.frontEndMenu << ").";
        ClientLog::instance().write(message.str());
        visibilityLogged_.store(true);
    }

    renderer_.setDevice(frame.device);
    context_->SetDimensions({static_cast<int>(frame.width), static_cast<int>(frame.height)});
    static_cast<void>(context_->Update());
    if (!shouldShow)
        return;

    if (!renderer_.beginFrame(frame.width, frame.height))
        return;

    static_cast<void>(context_->Render());
    renderer_.endFrame();
    frames_.fetch_add(1);

    if (renderer_.drawCalls() > 0 && !firstGeometryLogged_.exchange(true))
        ClientLog::instance().write("RmlUi rendered its first D3D9 geometry batch.");
}

void RmlUiRuntime::updateVisibility(bool visible)
{
    if (!foundationDocument_)
        return;

    if (visible)
        foundationDocument_->Show(Rml::ModalFlag::None, Rml::FocusFlag::None);
    else
        foundationDocument_->Hide();
    visible_.store(visible);
}

void RmlUiRuntime::onDeviceLost(IDirect3DDevice9&)
{
    if (initialized_.load())
        ClientLog::instance().write("RmlUi observed D3D9 device lost.");
}

void RmlUiRuntime::onDeviceReset(IDirect3DDevice9& device)
{
    std::lock_guard lock(mutex_);
    renderer_.setDevice(device);
    if (initialized_.load())
        ClientLog::instance().write("RmlUi observed D3D9 device reset.");
}
} // namespace omp_plus::client
