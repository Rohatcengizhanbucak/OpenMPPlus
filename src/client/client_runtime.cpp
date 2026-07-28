#include "client_runtime.hpp"

#include "client_log.hpp"
#include "crash_diagnostics.hpp"
#include "d3d9_render_backend.hpp"
#include "game_input_module.hpp"
#include "openmp_plus/protocol.hpp"
#include "rmlui_runtime.hpp"
#include "transport_module.hpp"

#include <memory>

namespace omp_plus::client
{
namespace
{
DWORD WINAPI bootstrapClient(LPVOID)
{
    static_cast<void>(ClientRuntime::instance().initialize());
    return 0;
}
} // namespace

ClientRuntime& ClientRuntime::instance()
{
    static ClientRuntime runtime;
    return runtime;
}

void ClientRuntime::setModule(HMODULE module)
{
    module_ = module;
}

void ClientRuntime::scheduleBootstrap()
{
    if (bootstrapThread_.load())
        return;

    shutdownRequested_.store(false);
    DWORD threadId{};
    HANDLE thread = CreateThread(nullptr, 0, bootstrapClient, nullptr, CREATE_SUSPENDED, &threadId);
    if (!thread)
        return;

    bootstrapThreadId_.store(threadId);
    bootstrapThread_.store(thread);
    ResumeThread(thread);
}

bool ClientRuntime::initialize()
{
    std::lock_guard lock(mutex_);
    if (running_.load())
        return true;
    if (shutdownRequested_.load())
        return false;

    ClientLog::instance().initialize(module_);

    if (runtime_.moduleCount() == 0)
    {
        auto diagnostics = std::make_unique<CrashDiagnostics>(module_);
        crashDiagnostics_ = diagnostics.get();
        if (!runtime_.add(std::move(diagnostics)))
            return false;

        auto render = std::make_unique<D3D9RenderBackend>();
        renderModule_ = render.get();
        if (!runtime_.add(std::move(render)))
            return false;

        auto transport = std::make_unique<TransportModule>(input_);
        transportModule_ = transport.get();

        auto rmlUi =
            std::make_unique<RmlUiRuntime>(*renderModule_, *transportModule_, module_);
        rmlUiModule_ = rmlUi.get();
        if (!runtime_.add(std::move(rmlUi)))
            return false;

        if (!runtime_.add(std::move(transport)))
            return false;

        auto gameInput = std::make_unique<GameInputModule>(*transportModule_, *rmlUiModule_);
        gameInputModule_ = gameInput.get();
        if (!runtime_.add(std::move(gameInput)))
            return false;
    }

    if (!runtime_.start())
    {
        runtime_.stop();
        return false;
    }

    running_.store(true);
    ClientLog::instance().write("Client runtime initialized.");
    return true;
}

void ClientRuntime::shutdown() noexcept
{
    shutdownRequested_.store(true);

    HANDLE bootstrap = bootstrapThread_.exchange(nullptr);
    if (bootstrap)
    {
        if (GetCurrentThreadId() != bootstrapThreadId_.load())
            WaitForSingleObject(bootstrap, 3000);
        CloseHandle(bootstrap);
    }
    bootstrapThreadId_.store(0);

    std::lock_guard lock(mutex_);
    if (running_.exchange(false))
    {
        runtime_.stop();
        input_.releaseOwner("client_transport");
        ClientLog::instance().write("Client runtime stopped.");
    }
}

void ClientRuntime::requestStop() noexcept
{
    shutdownRequested_.store(true);
    if (renderModule_)
        renderModule_->requestStop();
    if (rmlUiModule_)
        rmlUiModule_->requestStop();
    if (transportModule_)
        transportModule_->requestStop();
}

bool ClientRuntime::isRunning() const
{
    return running_.load();
}

HMODULE ClientRuntime::module() const
{
    return module_;
}

InputManager& ClientRuntime::input()
{
    return input_;
}
} // namespace omp_plus::client

extern "C"
{
    __declspec(dllexport) bool OpenMPPlus_Initialize()
    {
        return omp_plus::client::ClientRuntime::instance().initialize();
    }

    __declspec(dllexport) void OpenMPPlus_Shutdown()
    {
        omp_plus::client::ClientRuntime::instance().shutdown();
    }

    __declspec(dllexport) unsigned OpenMPPlus_ProtocolVersion()
    {
        return omp_plus::protocol::kProtocolVersion;
    }

    __declspec(dllexport) bool OpenMPPlus_WriteDiagnosticSnapshot()
    {
        return omp_plus::client::CrashDiagnostics::writeManualSnapshot();
    }
}
