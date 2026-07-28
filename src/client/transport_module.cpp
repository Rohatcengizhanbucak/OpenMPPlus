#include "transport_module.hpp"

#include "client_log.hpp"

#include <chrono>
#include <sstream>

namespace omp_plus::client
{
std::string_view TransportModule::name() const
{
    return "client_transport";
}

bool TransportModule::start()
{
    if (active_.exchange(true))
        return true;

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

void TransportModule::stop() noexcept
{
    requestStop();
    if (worker_.joinable())
        worker_.join();
}

void TransportModule::requestStop() noexcept
{
    active_.store(false);
    if (worker_.joinable())
        worker_.request_stop();
}

void TransportModule::run(std::stop_token stopToken)
{
    using namespace std::chrono_literals;

    controller_.start();
    ConnectionController::State previousState = controller_.state();
    ClientLog::instance().write("Client transport worker started.");

    while (!stopToken.stop_requested() && active_.load())
    {
        controller_.tick();
        const ConnectionController::State currentState = controller_.state();
        if (currentState != previousState)
        {
            std::ostringstream message;
            message << "Connection state: " << toString(previousState) << " -> "
                    << toString(currentState) << '.';
            ClientLog::instance().write(message.str());
            previousState = currentState;
        }
        std::this_thread::sleep_for(50ms);
    }

    controller_.stop();
    const ConnectionController::Diagnostics& diagnostics = controller_.diagnostics();
    std::ostringstream message;
    message << "Client transport stopped: handshakes=" << diagnostics.handshakes
            << " reconnects=" << diagnostics.reconnects << " sent=" << diagnostics.framesSent
            << " received=" << diagnostics.framesReceived
            << " rejected=" << diagnostics.framesRejected << '.';
    ClientLog::instance().write(message.str());
    active_.store(false);
}
} // namespace omp_plus::client
