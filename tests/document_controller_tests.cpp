#include "test_support.hpp"

#include "openmp_plus/document_controller.hpp"

#include <chrono>
#include <vector>

namespace
{
omp_plus::protocol::UiDocumentOpen document(std::uint64_t sessionId)
{
    using namespace omp_plus;
    return {.documentSessionId = sessionId,
            .documentId = 40,
            .lifetimeMilliseconds = 1000,
            .title = "Storage",
            .slots = {{.id = 1, .enabled = true, .label = "Bag", .value = "Water"},
                      {.id = 2, .enabled = false, .label = "Locked", .value = "Rifle"}},
            .actions = {{.id = 1, .slotId = 1, .flags = 0, .enabled = true, .label = "Take"},
                        {.id = 2,
                         .slotId = 0,
                         .flags = static_cast<std::uint16_t>(
                             protocol::UiActionFlag::CloseOnSuccess),
                         .enabled = true,
                         .label = "Close"}}};
}
} // namespace

void runDocumentControllerTests()
{
    using namespace std::chrono_literals;
    using namespace omp_plus;

    const DocumentController::Clock::time_point start{};
    InputManager input;
    DocumentController controller(input);
    std::vector<protocol::UiDocumentActionRequest> actions;
    std::vector<std::uint64_t> closes;
    controller.setActionSender(
        [&actions](const protocol::UiDocumentActionRequest& request,
                   DocumentController::Clock::time_point)
        {
            actions.push_back(request);
            return true;
        });
    controller.setCloseSender(
        [&closes](std::uint64_t sessionId, DocumentController::Clock::time_point)
        {
            closes.push_back(sessionId);
            return true;
        });

    OMP_REQUIRE(controller.applyOpen(document(100), start));
    DocumentController::Snapshot snapshot = controller.snapshot(start);
    OMP_REQUIRE(snapshot.active);
    OMP_REQUIRE(snapshot.interactive);
    OMP_REQUIRE(input.snapshot(start).blocksGameControls);

    protocol::UiDocumentActionRequest valid{
        .documentSessionId = 100,
        .documentId = 40,
        .actionId = 1,
        .slotId = 1,
        .payload = {}};
    OMP_REQUIRE(isUiDocumentActionAllowed(snapshot, valid));
    OMP_REQUIRE(controller.perform(valid, start + 1ms));
    OMP_REQUIRE(actions.size() == 1);
    OMP_REQUIRE(controller.snapshot(start + 2ms).active);

    protocol::UiDocumentActionRequest stale = valid;
    stale.documentSessionId = 999;
    OMP_REQUIRE(!controller.perform(stale, start + 3ms));
    stale = valid;
    stale.slotId = 2;
    OMP_REQUIRE(!controller.perform(stale, start + 3ms));
    stale = valid;
    stale.payload = "forged";
    OMP_REQUIRE(!controller.perform(stale, start + 3ms));

    controller.tick({.focused = false}, start + 4ms);
    OMP_REQUIRE(controller.snapshot(start + 5ms).active);
    OMP_REQUIRE(!controller.snapshot(start + 5ms).interactive);
    OMP_REQUIRE(!input.snapshot(start + 5ms).blocksGameControls);
    controller.tick({}, start + 6ms);
    OMP_REQUIRE(controller.snapshot(start + 7ms).interactive);

    controller.tick({.escape = true}, start + 8ms);
    OMP_REQUIRE(!controller.snapshot(start + 9ms).active);
    OMP_REQUIRE(closes.size() == 1);
    OMP_REQUIRE(closes[0] == 100);
    OMP_REQUIRE(input.activeLeaseCount() == 0);

    OMP_REQUIRE(controller.applyOpen(document(200), start + 10ms));
    const protocol::UiDocumentActionRequest close{
        .documentSessionId = 200,
        .documentId = 40,
        .actionId = 2,
        .slotId = 0,
        .payload = {}};
    OMP_REQUIRE(controller.perform(close, start + 11ms));
    OMP_REQUIRE(!controller.snapshot(start + 12ms).active);
    OMP_REQUIRE(input.activeLeaseCount() == 0);

    OMP_REQUIRE(controller.applyOpen(document(300), start + 20ms));
    OMP_REQUIRE(!controller.snapshot(start + 1020ms).active);
    OMP_REQUIRE(input.activeLeaseCount() == 0);
}
