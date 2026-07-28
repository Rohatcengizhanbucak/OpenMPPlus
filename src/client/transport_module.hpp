#pragma once

#include "openmp_plus/connection_controller.hpp"
#include "openmp_plus/runtime.hpp"
#include "win32_rak_transport.hpp"

#include <atomic>
#include <string_view>
#include <thread>

namespace omp_plus::client
{
class TransportModule final : public Module
{
  public:
    [[nodiscard]] std::string_view name() const override;
    [[nodiscard]] bool start() override;
    void stop() noexcept override;
    void requestStop() noexcept;

  private:
    void run(std::stop_token stopToken);

    Win32RakTransport transport_;
    ConnectionController controller_{transport_};
    std::jthread worker_;
    std::atomic_bool active_{false};
};
} // namespace omp_plus::client
