#include "rmlui_runtime.hpp"

#include "client_log.hpp"
#include "gta_ui_state.hpp"
#include "openmp_plus/asset_store.hpp"
#include "openmp_plus/ui_debugger.hpp"
#include "openmp_plus/ui_localization.hpp"
#include "openmp_plus/ui_scaling.hpp"
#include "openmp_plus/ui_visibility.hpp"
#include "transport_module.hpp"

#include <RmlUi/Core.h>
#include <RmlUi/Core/Element.h>
#include <RmlUi/Core/Input.h>
#include <RmlUi/Core/Property.h>
#include <RmlUi/Debugger.h>

#include <algorithm>
#include <array>
#include <filesystem>
#include <sstream>

namespace omp_plus::client
{
namespace
{
constexpr std::string_view kContextName = "openmp-plus";
constexpr std::string_view kDataModelName = "openmp_plus";
constexpr int kMaxCursorShowAdjustments = 32;
constexpr std::uint32_t kDefaultWindowDpi = 96;

bool asyncKeyDown(int key)
{
    return (GetAsyncKeyState(key) & 0x8000) != 0;
}

std::filesystem::path effectiveModulePath(const std::filesystem::path& reportedPath)
{
    const HANDLE file =
        CreateFileW(reportedPath.c_str(), FILE_READ_ATTRIBUTES,
                    FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr,
                    OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE)
        return reportedPath;

    std::array<wchar_t, 32768> resolved{};
    const DWORD length =
        GetFinalPathNameByHandleW(file, resolved.data(), static_cast<DWORD>(resolved.size()),
                                  FILE_NAME_NORMALIZED | VOLUME_NAME_DOS);
    CloseHandle(file);
    if (length == 0 || length >= resolved.size())
        return reportedPath;

    std::wstring path(resolved.data(), length);
    constexpr std::wstring_view kUncPrefix = L"\\\\?\\UNC\\";
    constexpr std::wstring_view kPathPrefix = L"\\\\?\\";
    if (path.starts_with(kUncPrefix))
        path = L"\\\\" + path.substr(kUncPrefix.size());
    else if (path.starts_with(kPathPrefix))
        path.erase(0, kPathPrefix.size());
    return path;
}

int keyModifiers()
{
    int modifiers = 0;
    if (GetKeyState(VK_CAPITAL) & 1)
        modifiers |= Rml::Input::KM_CAPSLOCK;
    if (GetKeyState(VK_NUMLOCK) & 1)
        modifiers |= Rml::Input::KM_NUMLOCK;
    if (asyncKeyDown(VK_SHIFT))
        modifiers |= Rml::Input::KM_SHIFT;
    if (asyncKeyDown(VK_CONTROL))
        modifiers |= Rml::Input::KM_CTRL;
    if (asyncKeyDown(VK_MENU))
        modifiers |= Rml::Input::KM_ALT;
    return modifiers;
}

std::filesystem::path assetRoot(HMODULE module)
{
    std::array<wchar_t, 32768> path{};
    const DWORD length = GetModuleFileNameW(module, path.data(), static_cast<DWORD>(path.size()));
    if (length == 0 || length >= path.size())
        return {};

    const std::filesystem::path modulePath =
        effectiveModulePath(std::filesystem::path(path.data()));
    return modulePath.parent_path() / L"openmp-plus" / L"ui";
}

std::uint32_t queryWindowDpi(HWND window)
{
    using GetDpiForWindowFunction = UINT(WINAPI*)(HWND);
    static const auto getDpiForWindow = reinterpret_cast<GetDpiForWindowFunction>(
        GetProcAddress(GetModuleHandleW(L"user32.dll"), "GetDpiForWindow"));

    if (window && getDpiForWindow)
    {
        const UINT dpi = getDpiForWindow(window);
        if (dpi > 0)
            return dpi;
    }

    HDC deviceContext = window ? GetDC(window) : nullptr;
    if (!deviceContext)
        return kDefaultWindowDpi;
    const int dpi = GetDeviceCaps(deviceContext, LOGPIXELSX);
    static_cast<void>(ReleaseDC(window, deviceContext));
    return dpi > 0 ? static_cast<std::uint32_t>(dpi) : kDefaultWindowDpi;
}

UiViewportInput viewportInput(const D3D9RenderBackend::FrameContext& frame)
{
    UiViewportInput input{.backBufferWidth = frame.width,
                          .backBufferHeight = frame.height,
                          .windowDpi = queryWindowDpi(frame.window)};
    RECT client{};
    if (frame.window && GetClientRect(frame.window, &client))
    {
        const int width = client.right - client.left;
        const int height = client.bottom - client.top;
        if (width > 0 && height > 0)
        {
            input.clientWidth = static_cast<std::uint32_t>(width);
            input.clientHeight = static_cast<std::uint32_t>(height);
        }
    }
    return input;
}

std::string environmentLocaleOverride()
{
    std::array<char, 128> value{};
    const DWORD length =
        GetEnvironmentVariableA("OPENMP_PLUS_LOCALE", value.data(),
                                static_cast<DWORD>(value.size()));
    if (length == 0 || length >= value.size())
        return {};
    return std::string(value.data(), length);
}

std::string environmentDebuggerRequest()
{
    std::array<char, 32> value{};
    const DWORD length =
        GetEnvironmentVariableA("OPENMP_PLUS_UI_DEBUGGER", value.data(),
                                static_cast<DWORD>(value.size()));
    if (length == 0 || length >= value.size())
        return {};
    return std::string(value.data(), length);
}

std::string systemLocaleTag()
{
    std::array<wchar_t, LOCALE_NAME_MAX_LENGTH> value{};
    const int length =
        GetUserDefaultLocaleName(value.data(), static_cast<int>(value.size()));
    if (length <= 1)
        return {};

    const int utf8Length =
        WideCharToMultiByte(CP_UTF8, 0, value.data(), length - 1, nullptr, 0, nullptr, nullptr);
    if (utf8Length <= 0)
        return {};

    std::string locale(static_cast<std::size_t>(utf8Length), '\0');
    if (WideCharToMultiByte(CP_UTF8, 0, value.data(), length - 1, locale.data(), utf8Length,
                            nullptr, nullptr) != utf8Length)
    {
        return {};
    }
    return locale;
}
} // namespace

RmlUiRuntime::RmlUiRuntime(D3D9RenderBackend& renderBackend,
                           TransportModule& transport,
                           HMODULE module)
    : renderBackend_(renderBackend), transport_(transport),
      fileInterface_(AssetStore(assetRoot(module)))
{
    const std::string preferred = environmentLocaleOverride();
    const std::string system = systemLocaleTag();
    const UiTextCatalog catalog = uiTextCatalog(selectUiLocale(preferred, system));
    localeTag_ = catalog.localeTag;
    runtimeStatus_ = catalog.runtimeReady;
    targetModifierKey_ = catalog.targetModifierKey;
    targetCloseHint_ = catalog.targetCloseHint;
    debuggerRequested_ = isUiDebuggerRequested(environmentDebuggerRequest());

    std::ostringstream message;
    message << "RmlUi locale selected: override="
            << (preferred.empty() ? "<auto>" : preferred) << " system="
            << (system.empty() ? "<unknown>" : system) << " resolved=" << localeTag_ << '.';
    ClientLog::instance().write(message.str());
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
    modelUpdates_.store(0);
    eventsQueued_.store(0);
    eventsRejected_.store(0);
    debuggerInitialized_.store(false);
    debuggerVisible_.store(false);
    inputCaptured_.store(false);
    debuggerState_ = {};
    vehicleLayoutLogged_ = false;
    densityIndependentPixelRatio_.store(1.0F);
    safeLeft_.store(0);
    safeTop_.store(0);
    safeRight_.store(0);
    safeBottom_.store(0);
    viewportLayout_ = {};
    viewportLayoutApplied_ = false;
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
            .dataModelBound = dataModelBound_.load(),
            .visible = visible_.load(),
            .debuggerRequested = debuggerRequested_,
            .debuggerInitialized = debuggerInitialized_.load(),
            .debuggerVisible = debuggerVisible_.load(),
            .inputCaptured = inputCaptured_.load(),
            .frames = frames_.load(),
            .drawCalls = renderer_.drawCalls(),
            .modelUpdates = modelUpdates_.load(),
            .eventsQueued = eventsQueued_.load(),
            .eventsRejected = eventsRejected_.load(),
            .densityIndependentPixelRatio = densityIndependentPixelRatio_.load(),
            .safeLeft = safeLeft_.load(),
            .safeTop = safeTop_.load(),
            .safeRight = safeRight_.load(),
            .safeBottom = safeBottom_.load()};
}

bool RmlUiRuntime::isInputCaptured() const noexcept
{
    return inputCaptured_.load();
}

bool RmlUiRuntime::initialize(const D3D9RenderBackend::FrameContext& frame)
{
    renderer_.setDevice(frame.device);
    systemInterface_.setWindow(frame.window);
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

    const auto releaseContext = [this]()
    {
        safeZoneElement_ = nullptr;
        foundationDocument_ = nullptr;
        if (dataModelBound_.load() && context_)
            static_cast<void>(context_->RemoveDataModel(Rml::String(kDataModelName)));
        dataModelHandle_ = {};
        dataModelBound_.store(false);
        static_cast<void>(Rml::RemoveContext(Rml::String(kContextName)));
        context_ = nullptr;
        Rml::Shutdown();
    };

    if (!initializeDataModel())
    {
        ClientLog::instance().write("RmlUi openmp_plus data model creation failed.");
        releaseContext();
        return false;
    }

    foundationDocument_ = context_->LoadDocument("foundation.rml");
    if (!foundationDocument_)
    {
        ClientLog::instance().write("RmlUi foundation document could not be loaded.");
        releaseContext();
        return false;
    }

    safeZoneElement_ = foundationDocument_->GetElementById("safe-zone");
    if (!safeZoneElement_)
    {
        ClientLog::instance().write("RmlUi foundation document is missing its safe-zone root.");
        releaseContext();
        return false;
    }

    foundationDocument_->SetAttribute("lang", localeTag_);
    if (debuggerRequested_)
    {
        const bool initialized = Rml::Debugger::Initialise(context_);
        debuggerInitialized_.store(initialized);
        if (initialized)
        {
            Rml::Debugger::SetVisible(false);
            ClientLog::instance().write(
                "RmlUi developer debugger initialized; press F10 to toggle.");
        }
        else
        {
            ClientLog::instance().write(
                "RmlUi developer debugger was requested but could not be initialized.");
        }
    }
    updateViewportLayout(frame);
    initialized_.store(true);
    documentLoaded_.store(true);

    std::ostringstream message;
    message << "RmlUi " << Rml::GetVersion() << " initialized; foundation.rml loaded at "
            << frame.width << 'x' << frame.height << '.';
    ClientLog::instance().write(message.str());
    return true;
}

bool RmlUiRuntime::initializeDataModel()
{
    Rml::DataModelConstructor constructor =
        context_->CreateDataModel(Rml::String(kDataModelName));
    if (!constructor)
        return false;

    auto option = constructor.RegisterStruct<TargetUiOption>();
    auto documentSlot = constructor.RegisterStruct<protocol::UiDocumentSlot>();
    auto documentAction = constructor.RegisterStruct<protocol::UiDocumentAction>();
    if (!option || !option.RegisterMember("id", &TargetUiOption::id) ||
        !option.RegisterMember("enabled", &TargetUiOption::enabled) ||
        !option.RegisterMember("label", &TargetUiOption::label) ||
        !constructor.RegisterArray<std::vector<TargetUiOption>>() ||
        !documentSlot ||
        !documentSlot.RegisterMember("id", &protocol::UiDocumentSlot::id) ||
        !documentSlot.RegisterMember("enabled", &protocol::UiDocumentSlot::enabled) ||
        !documentSlot.RegisterMember("label", &protocol::UiDocumentSlot::label) ||
        !documentSlot.RegisterMember("value", &protocol::UiDocumentSlot::value) ||
        !constructor.RegisterArray<std::vector<protocol::UiDocumentSlot>>() ||
        !documentAction ||
        !documentAction.RegisterMember("id", &protocol::UiDocumentAction::id) ||
        !documentAction.RegisterMember("slot_id", &protocol::UiDocumentAction::slotId) ||
        !documentAction.RegisterMember("flags", &protocol::UiDocumentAction::flags) ||
        !documentAction.RegisterMember("enabled", &protocol::UiDocumentAction::enabled) ||
        !documentAction.RegisterMember("label", &protocol::UiDocumentAction::label) ||
        !constructor.RegisterArray<std::vector<protocol::UiDocumentAction>>() ||
        !constructor.Bind("ui_locale", &localeTag_) ||
        !constructor.Bind("runtime_status", &runtimeStatus_) ||
        !constructor.Bind("target_modifier_key", &targetModifierKey_) ||
        !constructor.Bind("target_close_hint", &targetCloseHint_) ||
        !constructor.Bind("target_active", &targetModel_.active) ||
        !constructor.Bind("target_menu_open", &targetModel_.menuOpen) ||
        !constructor.Bind("target_prompt_visible", &targetModel_.promptVisible) ||
        !constructor.Bind("target_context_id", &targetModel_.contextId) ||
        !constructor.Bind("target_id", &targetModel_.targetId) ||
        !constructor.Bind("target_title", &targetModel_.title) ||
        !constructor.Bind("target_primary_action", &targetModel_.primaryAction) ||
        !constructor.Bind("target_options", &targetModel_.options) ||
        !constructor.Bind("document_active", &documentModel_.active) ||
        !constructor.Bind("document_interactive", &documentModel_.interactive) ||
        !constructor.Bind("document_session_id", &documentModel_.documentSessionId) ||
        !constructor.Bind("document_id", &documentModel_.documentId) ||
        !constructor.Bind("document_title", &documentModel_.title) ||
        !constructor.Bind("document_slots", &documentModel_.slots) ||
        !constructor.Bind("document_actions", &documentModel_.actions) ||
        !constructor.Bind("vehicle_active", &vehicleModel_.active) ||
        !constructor.Bind("vehicle_id", &vehicleModel_.vehicleId) ||
        !constructor.Bind("vehicle_speed", &vehicleModel_.speedKph) ||
        !constructor.Bind("vehicle_health", &vehicleModel_.healthPercent) ||
        !constructor.Bind("vehicle_fuel", &vehicleModel_.fuelPercent) ||
        !constructor.Bind("vehicle_engine", &vehicleModel_.engine) ||
        !constructor.Bind("vehicle_locked", &vehicleModel_.locked) ||
        !constructor.Bind("vehicle_lights", &vehicleModel_.lights))
    {
        static_cast<void>(context_->RemoveDataModel(Rml::String(kDataModelName)));
        return false;
    }

    if (!constructor.BindEventCallback(
            "target_select",
            [this](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList& arguments)
            { handleTargetSelection(arguments); }))
    {
        static_cast<void>(context_->RemoveDataModel(Rml::String(kDataModelName)));
        return false;
    }
    if (!constructor.BindEventCallback(
            "document_action",
            [this](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList& arguments)
            { handleDocumentAction(arguments); }))
    {
        static_cast<void>(context_->RemoveDataModel(Rml::String(kDataModelName)));
        return false;
    }

    dataModelHandle_ = constructor.GetModelHandle();
    dataModelBound_.store(true);
    ClientLog::instance().write("RmlUi openmp_plus data model and target event bridge bound.");
    return true;
}

void RmlUiRuntime::shutdown() noexcept
{
    releaseModalInput();
    if (debuggerInitialized_.exchange(false))
        Rml::Debugger::Shutdown();
    debuggerVisible_.store(false);
    inputCaptured_.store(false);
    debuggerState_ = {};
    vehicleLayoutLogged_ = false;
    if (initialized_.load())
    {
        safeZoneElement_ = nullptr;
        foundationDocument_ = nullptr;
        if (dataModelBound_.load() && context_)
            static_cast<void>(context_->RemoveDataModel(Rml::String(kDataModelName)));
        dataModelHandle_ = {};
        context_ = nullptr;
        static_cast<void>(Rml::RemoveContext(Rml::String(kContextName)));
        Rml::Shutdown();
        ClientLog::instance().write("RmlUi runtime stopped.");
    }

    initialized_.store(false);
    documentLoaded_.store(false);
    dataModelBound_.store(false);
    visible_.store(false);
    visibilityLogged_.store(false);
    targetModel_ = {};
    documentModel_ = {};
    vehicleModel_ = {};
    viewportLayout_ = {};
    viewportLayoutApplied_ = false;
    densityIndependentPixelRatio_.store(1.0F);
    safeLeft_.store(0);
    safeTop_.store(0);
    safeRight_.store(0);
    safeBottom_.store(0);
    systemInterface_.setWindow(nullptr);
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

    synchronizeDataModel();
    renderer_.setDevice(frame.device);
    systemInterface_.setWindow(frame.window);
    context_->SetDimensions({static_cast<int>(frame.width), static_cast<int>(frame.height)});
    updateViewportLayout(frame);
    updateDeveloperDebugger(shouldShow);
    processModalInput(frame,
                      shouldShow &&
                          (targetModel_.menuOpen ||
                           (documentModel_.active && documentModel_.interactive) ||
                           debuggerVisible_.load()));
    static_cast<void>(context_->Update());
    if (!vehicleModel_.active)
    {
        vehicleLayoutLogged_ = false;
    }
    else if (!vehicleLayoutLogged_)
    {
        vehicleLayoutLogged_ = true;
        Rml::Element* vehicleElement =
            foundationDocument_ ? foundationDocument_->GetElementById("vehicle-hud") : nullptr;
        if (!vehicleElement)
        {
            ClientLog::instance().write(
                "RmlUi vehicle HUD element is missing from the foundation document.");
        }
        else
        {
            const Rml::Vector2f offset =
                vehicleElement->GetAbsoluteOffset(Rml::BoxArea::Border);
            const Rml::Vector2f size =
                vehicleElement->GetBox().GetSize(Rml::BoxArea::Border);
            std::ostringstream layoutMessage;
            layoutMessage << "RmlUi vehicle HUD layout: display="
                          << static_cast<int>(vehicleElement->GetDisplay())
                          << " hidden=" << vehicleElement->IsClassSet("hidden")
                          << " classes='" << vehicleElement->GetClassNames()
                          << "' offset=" << offset.x << ',' << offset.y
                          << " size=" << size.x << 'x' << size.y << '.';
            ClientLog::instance().write(layoutMessage.str());
        }
    }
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

void RmlUiRuntime::updateViewportLayout(const D3D9RenderBackend::FrameContext& frame)
{
    if (!context_ || !safeZoneElement_)
        return;

    const UiViewportInput input = viewportInput(frame);
    const UiViewportLayout layout = calculateUiViewportLayout(input);
    if (viewportLayoutApplied_ && layout == viewportLayout_)
        return;

    context_->SetDensityIndependentPixelRatio(layout.densityIndependentPixelRatio);
    static_cast<void>(safeZoneElement_->SetProperty(
        Rml::PropertyId::Left, Rml::Property(static_cast<float>(layout.safeLeft), Rml::Unit::PX)));
    static_cast<void>(safeZoneElement_->SetProperty(
        Rml::PropertyId::Top, Rml::Property(static_cast<float>(layout.safeTop), Rml::Unit::PX)));
    static_cast<void>(safeZoneElement_->SetProperty(
        Rml::PropertyId::Right,
        Rml::Property(static_cast<float>(layout.safeRight), Rml::Unit::PX)));
    static_cast<void>(safeZoneElement_->SetProperty(
        Rml::PropertyId::Bottom,
        Rml::Property(static_cast<float>(layout.safeBottom), Rml::Unit::PX)));

    viewportLayout_ = layout;
    viewportLayoutApplied_ = true;
    densityIndependentPixelRatio_.store(layout.densityIndependentPixelRatio);
    safeLeft_.store(layout.safeLeft);
    safeTop_.store(layout.safeTop);
    safeRight_.store(layout.safeRight);
    safeBottom_.store(layout.safeBottom);

    std::ostringstream message;
    message << "RmlUi viewport layout: backbuffer=" << input.backBufferWidth << 'x'
            << input.backBufferHeight << " client=" << input.clientWidth << 'x'
            << input.clientHeight << " dpi=" << input.windowDpi
            << " dpRatio=" << layout.densityIndependentPixelRatio << " safe="
            << layout.safeLeft << ',' << layout.safeTop << ',' << layout.safeRight << ','
            << layout.safeBottom << '.';
    ClientLog::instance().write(message.str());
}

void RmlUiRuntime::updateDeveloperDebugger(bool passiveUiVisible)
{
    const UiDebuggerUpdate update =
        updateUiDebugger(debuggerState_, debuggerInitialized_.load(), passiveUiVisible,
                         asyncKeyDown(VK_F10));
    if (!update.visibilityChanged)
        return;

    Rml::Debugger::SetVisible(update.visible);
    debuggerVisible_.store(update.visible);
    ClientLog::instance().write(update.visible ? "RmlUi developer debugger shown."
                                               : "RmlUi developer debugger hidden.");
}

void RmlUiRuntime::handleTargetSelection(const Rml::VariantList& arguments)
{
    const std::uint32_t optionId =
        arguments.size() == 1 ? arguments[0].Get<std::uint32_t>(0) : 0;
    const auto option =
        std::find_if(targetModel_.options.begin(), targetModel_.options.end(),
                     [optionId](const TargetUiOption& candidate)
                     { return candidate.id == optionId && candidate.enabled; });
    const TargetUiSelection selection{.contextId = targetModel_.contextId,
                                      .targetId = targetModel_.targetId,
                                      .optionId = optionId};
    const bool modelAllows = targetModel_.active && targetModel_.menuOpen &&
                             option != targetModel_.options.end();
    if (!modelAllows || !transport_.queueTargetSelection(selection))
    {
        eventsRejected_.fetch_add(1);
        std::ostringstream message;
        message << "RmlUi rejected target event: context=" << selection.contextId
                << " target=" << selection.targetId << " option=" << selection.optionId << '.';
        ClientLog::instance().write(message.str());
        return;
    }

    eventsQueued_.fetch_add(1);
    std::ostringstream message;
    message << "RmlUi queued target event: context=" << selection.contextId
            << " target=" << selection.targetId << " option=" << selection.optionId << '.';
    ClientLog::instance().write(message.str());
}

void RmlUiRuntime::handleDocumentAction(const Rml::VariantList& arguments)
{
    const std::uint32_t actionId =
        arguments.size() == 1 ? arguments[0].Get<std::uint32_t>(0) : 0;
    const auto action = std::find_if(
        documentModel_.actions.begin(), documentModel_.actions.end(),
        [actionId](const protocol::UiDocumentAction& candidate)
        { return candidate.id == actionId && candidate.enabled; });
    const protocol::UiDocumentActionRequest request{
        .documentSessionId = documentModel_.documentSessionId,
        .documentId = documentModel_.documentId,
        .actionId = actionId,
        .slotId = action == documentModel_.actions.end() ? 0 : action->slotId,
        .payload = {}};
    const bool modelAllows =
        documentModel_.active && documentModel_.interactive &&
        action != documentModel_.actions.end();
    if (!modelAllows || !transport_.queueDocumentAction(request))
    {
        eventsRejected_.fetch_add(1);
        std::ostringstream message;
        message << "RmlUi rejected UI document event: session="
                << request.documentSessionId << " document=" << request.documentId
                << " action=" << request.actionId << " slot=" << request.slotId << '.';
        ClientLog::instance().write(message.str());
        return;
    }

    eventsQueued_.fetch_add(1);
    std::ostringstream message;
    message << "RmlUi queued UI document event: session=" << request.documentSessionId
            << " document=" << request.documentId << " action=" << request.actionId
            << " slot=" << request.slotId << '.';
    ClientLog::instance().write(message.str());
}

void RmlUiRuntime::processModalInput(const D3D9RenderBackend::FrameContext& frame, bool enabled)
{
    if (!enabled || !frame.window || !IsWindow(frame.window))
    {
        releaseModalInput();
        return;
    }

    if (!modalInputActive_)
        activateModalInput(frame);

    POINT cursor{};
    if (GetCursorPos(&cursor) && ScreenToClient(frame.window, &cursor))
    {
        RECT client{};
        if (GetClientRect(frame.window, &client))
        {
            const int width = client.right - client.left;
            const int height = client.bottom - client.top;
            if (width > 0 && height > 0)
            {
                cursor.x = MulDiv(cursor.x, static_cast<int>(frame.width), width);
                cursor.y = MulDiv(cursor.y, static_cast<int>(frame.height), height);
            }
        }
        mouseX_ = cursor.x;
        mouseY_ = cursor.y;
        static_cast<void>(context_->ProcessMouseMove(mouseX_, mouseY_, keyModifiers()));
    }

    const SHORT leftMouseState = GetAsyncKeyState(VK_LBUTTON);
    const bool leftMouseDown = (leftMouseState & 0x8000) != 0;
    if (leftMouseDown && !leftMouseDown_)
    {
        const bool handled = context_->ProcessMouseButtonDown(0, keyModifiers());
        std::ostringstream message;
        message << "RmlUi mouse down: x=" << mouseX_ << " y=" << mouseY_
                << " handled=" << handled << '.';
        ClientLog::instance().write(message.str());
    }
    else if (!leftMouseDown && leftMouseDown_)
    {
        const bool handled = context_->ProcessMouseButtonUp(0, keyModifiers());
        std::ostringstream message;
        message << "RmlUi mouse up: x=" << mouseX_ << " y=" << mouseY_
                << " handled=" << handled << '.';
        ClientLog::instance().write(message.str());
    }
    else if (!leftMouseDown && !leftMouseDown_ && (leftMouseState & 1) != 0)
    {
        const bool downHandled = context_->ProcessMouseButtonDown(0, keyModifiers());
        const bool upHandled = context_->ProcessMouseButtonUp(0, keyModifiers());
        std::ostringstream message;
        message << "RmlUi mouse click pulse: x=" << mouseX_ << " y=" << mouseY_
                << " down=" << downHandled << " up=" << upHandled << '.';
        ClientLog::instance().write(message.str());
    }
    leftMouseDown_ = leftMouseDown;
}

void RmlUiRuntime::activateModalInput(const D3D9RenderBackend::FrameContext& frame)
{
    modalInputActive_ = true;
    modalWindow_ = frame.window;
    modalDevice_ = &frame.device;
    inputCaptured_.store(true);
    leftMouseDown_ = asyncKeyDown(VK_LBUTTON);
    mouseX_ = 0;
    mouseY_ = 0;
    cursorShowAdjustments_ = 0;
    d3dCursorOwned_ = false;

    const bool sampCursorOwned = sampCursorBridge_.acquire();
    systemInterface_.setNativeCursorUpdatesEnabled(!sampCursorOwned);
    if (!sampCursorOwned)
    {
        savedCursorClipValid_ = GetClipCursor(&savedCursorClip_) != FALSE;
        static_cast<void>(ClipCursor(nullptr));
        while (cursorShowAdjustments_ < kMaxCursorShowAdjustments)
        {
            const int displayCount = ShowCursor(TRUE);
            ++cursorShowAdjustments_;
            if (displayCount >= 0)
                break;
        }
        d3dCursorOwned_ = frame.device.ShowCursor(TRUE) == FALSE;
        static_cast<void>(SetCursor(LoadCursorA(nullptr, IDC_ARROW)));
    }

    systemInterface_.setWindow(frame.window);
    ClientLog::instance().write(sampCursorBridge_.ownsCursor()
                                    ? "RmlUi modal mouse input activated with SA-MP cursor mode."
                                    : "RmlUi modal mouse input activated with fallback cursor mode.");
}

void RmlUiRuntime::releaseModalInput() noexcept
{
    if (!modalInputActive_)
        return;

    // The context is updated again after this function returns. Keep native cursor
    // changes disabled so its hover reset cannot resurrect a Win32 cursor.
    systemInterface_.setNativeCursorUpdatesEnabled(false);
    if (context_ && leftMouseDown_)
        static_cast<void>(context_->ProcessMouseButtonUp(0, keyModifiers()));
    leftMouseDown_ = false;

    const bool usedSampCursor = sampCursorBridge_.ownsCursor();
    if (usedSampCursor)
        sampCursorBridge_.release();
    else if (d3dCursorOwned_ && modalDevice_)
        static_cast<void>(modalDevice_->ShowCursor(FALSE));
    d3dCursorOwned_ = false;
    modalDevice_ = nullptr;

    int cursorDisplayCount = 0;
    bool cursorDisplayCountKnown = false;
    for (int index = 0; index < cursorShowAdjustments_; ++index)
    {
        cursorDisplayCount = ShowCursor(FALSE);
        cursorDisplayCountKnown = true;
    }
    cursorShowAdjustments_ = 0;

    if (savedCursorClipValid_)
        static_cast<void>(ClipCursor(&savedCursorClip_));
    savedCursorClipValid_ = false;

    bool cursorRecentered = false;
    const bool gameForeground =
        modalWindow_ && IsWindow(modalWindow_) && GetForegroundWindow() == modalWindow_;
    if (!usedSampCursor && gameForeground)
    {
        if (!cursorDisplayCountKnown)
        {
            cursorDisplayCount = ShowCursor(FALSE);
            cursorDisplayCountKnown = true;
        }
        int forcedHideCalls = 0;
        while (cursorDisplayCount >= 0 && forcedHideCalls < kMaxCursorShowAdjustments)
        {
            cursorDisplayCount = ShowCursor(FALSE);
            ++forcedHideCalls;
        }

        RECT client{};
        if (GetClientRect(modalWindow_, &client))
        {
            POINT center{(client.left + client.right) / 2, (client.top + client.bottom) / 2};
            if (ClientToScreen(modalWindow_, &center))
                cursorRecentered = SetCursorPos(center.x, center.y) != FALSE;
        }
        static_cast<void>(SetCursor(nullptr));
    }

    modalWindow_ = nullptr;
    modalInputActive_ = false;
    inputCaptured_.store(false);
    std::ostringstream message;
    message << "RmlUi modal mouse input released: samp=" << usedSampCursor
            << " foreground=" << gameForeground
            << " displayCount="
            << (cursorDisplayCountKnown ? cursorDisplayCount : 0)
            << " recentered=" << cursorRecentered << '.';
    ClientLog::instance().write(message.str());
}

void RmlUiRuntime::synchronizeDataModel()
{
    TargetUiModel next = makeTargetUiModel(transport_.targetSnapshot());
    DocumentController::Snapshot nextDocument = transport_.documentSnapshot();
    VehicleController::Snapshot nextVehicle = transport_.vehicleSnapshot();
    // The remaining TTL is controller metadata, not a bound UI value. Excluding
    // it prevents a passive vehicle HUD from dirtying the data model every frame.
    nextVehicle.remainingMilliseconds = 0;
    const bool targetChanged = next != targetModel_;
    const bool documentChanged = nextDocument != documentModel_;
    const bool vehicleChanged = nextVehicle != vehicleModel_;
    if (!targetChanged && !documentChanged && !vehicleChanged)
        return;
    const bool deferTargetArrayClear =
        targetModel_.active && !next.active && next.options.empty();
    const bool deferDocumentArrayClear =
        documentModel_.active && !nextDocument.active &&
        nextDocument.slots.empty() && nextDocument.actions.empty();

    const auto update = [this]<typename Value>(std::string_view name,
                                               Value& current,
                                               Value& incoming)
    {
        if (current == incoming)
            return;
        current = std::move(incoming);
        dataModelHandle_.DirtyVariable(Rml::String(name));
    };

    update("target_active", targetModel_.active, next.active);
    update("target_menu_open", targetModel_.menuOpen, next.menuOpen);
    update("target_prompt_visible", targetModel_.promptVisible, next.promptVisible);
    update("target_context_id", targetModel_.contextId, next.contextId);
    update("target_id", targetModel_.targetId, next.targetId);
    update("target_title", targetModel_.title, next.title);
    update("target_primary_action", targetModel_.primaryAction, next.primaryAction);
    if (!deferTargetArrayClear)
        update("target_options", targetModel_.options, next.options);
    update("document_active", documentModel_.active, nextDocument.active);
    update("document_interactive", documentModel_.interactive, nextDocument.interactive);
    update("document_session_id", documentModel_.documentSessionId,
           nextDocument.documentSessionId);
    update("document_id", documentModel_.documentId, nextDocument.documentId);
    update("document_title", documentModel_.title, nextDocument.title);
    if (!deferDocumentArrayClear)
    {
        update("document_slots", documentModel_.slots, nextDocument.slots);
        update("document_actions", documentModel_.actions, nextDocument.actions);
    }
    update("vehicle_active", vehicleModel_.active, nextVehicle.active);
    update("vehicle_id", vehicleModel_.vehicleId, nextVehicle.vehicleId);
    update("vehicle_speed", vehicleModel_.speedKph, nextVehicle.speedKph);
    update("vehicle_health", vehicleModel_.healthPercent, nextVehicle.healthPercent);
    update("vehicle_fuel", vehicleModel_.fuelPercent, nextVehicle.fuelPercent);
    update("vehicle_engine", vehicleModel_.engine, nextVehicle.engine);
    update("vehicle_locked", vehicleModel_.locked, nextVehicle.locked);
    update("vehicle_lights", vehicleModel_.lights, nextVehicle.lights);
    modelUpdates_.fetch_add(1);

    if (targetChanged)
    {
        std::ostringstream message;
        message << "RmlUi target model updated: active=" << targetModel_.active
                << " menu=" << targetModel_.menuOpen << " target=" << targetModel_.targetId
                << " options=" << targetModel_.options.size() << '.';
        ClientLog::instance().write(message.str());
    }
    if (documentChanged)
    {
        std::ostringstream documentMessage;
        documentMessage << "RmlUi document model updated: active="
                        << documentModel_.active << " session="
                        << documentModel_.documentSessionId
                        << " document=" << documentModel_.documentId
                        << " slots=" << documentModel_.slots.size()
                        << " actions=" << documentModel_.actions.size() << '.';
        ClientLog::instance().write(documentMessage.str());
    }
    if (vehicleChanged)
    {
        std::ostringstream vehicleMessage;
        vehicleMessage << "RmlUi vehicle model updated: active=" << vehicleModel_.active
                       << " vehicle=" << vehicleModel_.vehicleId
                       << " speed=" << vehicleModel_.speedKph
                       << " health=" << vehicleModel_.healthPercent
                       << " fuel=" << vehicleModel_.fuelPercent << '.';
        ClientLog::instance().write(vehicleMessage.str());
    }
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
