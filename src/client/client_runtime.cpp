#include "client_runtime.hpp"

#include "openmp_plus/protocol.hpp"

#include <memory>
#include <string_view>

namespace omp_plus::client
{
namespace
{
class FoundationModule final : public Module
{
  public:
    [[nodiscard]] std::string_view name() const override
    {
        return "foundation";
    }

    [[nodiscard]] bool start() override
    {
        return true;
    }

    void stop() noexcept override {}
};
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

bool ClientRuntime::initialize()
{
    if (running_.load())
        return true;

    if (runtime_.moduleCount() == 0 && !runtime_.add(std::make_unique<FoundationModule>()))
    {
        return false;
    }

    if (!runtime_.start())
    {
        runtime_.stop();
        return false;
    }

    running_.store(true);
    OutputDebugStringA("[OpenMP+] Client foundation initialized.\n");
    return true;
}

void ClientRuntime::shutdown() noexcept
{
    if (!running_.exchange(false))
        return;

    runtime_.stop();
    input_.releaseOwner("foundation");
    OutputDebugStringA("[OpenMP+] Client foundation stopped.\n");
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
}
