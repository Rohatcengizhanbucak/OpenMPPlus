#pragma once

#include "openmp_plus/connection_controller.hpp"
#include "openmp_plus/document_controller.hpp"
#include "openmp_plus/runtime.hpp"
#include "openmp_plus/target_controller.hpp"
#include "openmp_plus/target_ui_model.hpp"
#include "openmp_plus/vehicle_controller.hpp"
#include "win32_rak_transport.hpp"

#include <atomic>
#include <deque>
#include <mutex>
#include <string_view>
#include <thread>

namespace omp_plus::client
{
class TransportModule final : public Module
{
  public:
    explicit TransportModule(InputManager& input);

    [[nodiscard]] std::string_view name() const override;
    [[nodiscard]] bool start() override;
    void stop() noexcept override;
    void requestStop() noexcept;
    [[nodiscard]] bool isReady() const;
    [[nodiscard]] bool isTargetMenuOpen() const;
    [[nodiscard]] TargetController::Snapshot targetSnapshot() const;
    [[nodiscard]] bool queueTargetSelection(TargetUiSelection selection);
    [[nodiscard]] DocumentController::Snapshot documentSnapshot() const;
    [[nodiscard]] bool
    queueDocumentAction(protocol::UiDocumentActionRequest request);
    [[nodiscard]] VehicleController::Snapshot vehicleSnapshot() const;

  private:
    void run(std::stop_token stopToken);
    void handleApplicationFrame(const protocol::Frame& frame,
                                ConnectionController::Clock::time_point now);
    [[nodiscard]] TargetController::InputState readTargetInput() const;
    [[nodiscard]] DocumentController::InputState readDocumentInput() const;
    void publishTargetSnapshot(TargetController::Clock::time_point now =
                                   TargetController::Clock::now());
    void drainTargetSelections(TargetController::Clock::time_point now);
    void clearTargetSelections();
    void publishDocumentSnapshot(DocumentController::Clock::time_point now =
                                     DocumentController::Clock::now());
    void drainDocumentActions(DocumentController::Clock::time_point now);
    void clearDocumentActions();
    void publishVehicleSnapshot(VehicleController::Clock::time_point now =
                                    VehicleController::Clock::now());

    static constexpr std::size_t kMaxQueuedTargetSelections = 16;
    static constexpr std::size_t kMaxQueuedDocumentActions = 16;

    Win32RakTransport transport_;
    ConnectionController controller_{transport_};
    TargetController target_;
    DocumentController document_;
    VehicleController vehicle_;
    std::jthread worker_;
    std::atomic_bool active_{false};
    std::atomic_bool ready_{false};
    std::atomic_bool targetMenuOpen_{false};
    mutable std::mutex targetSnapshotMutex_;
    TargetController::Snapshot targetSnapshot_;
    std::mutex targetSelectionMutex_;
    std::deque<TargetUiSelection> targetSelections_;
    mutable std::mutex documentSnapshotMutex_;
    DocumentController::Snapshot documentSnapshot_;
    std::mutex documentActionMutex_;
    std::deque<protocol::UiDocumentActionRequest> documentActions_;
    mutable std::mutex vehicleSnapshotMutex_;
    VehicleController::Snapshot vehicleSnapshot_;
};
} // namespace omp_plus::client
