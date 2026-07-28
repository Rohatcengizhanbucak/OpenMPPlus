#include "test_support.hpp"

#include "openmp_plus/document_registry.hpp"

#include <chrono>
#include <string>

void runDocumentRegistryTests()
{
    using namespace std::chrono_literals;
    using namespace omp_plus;

    std::uint64_t token = 500;
    DocumentRegistry registry([&token]() { return ++token; });
    const DocumentRegistry::Clock::time_point start{};

    OMP_REQUIRE(!registry.begin(-1, 10, "Storage", 1000, start));
    OMP_REQUIRE(registry.begin(7, 10, "Storage", 1000, start));
    const auto draft = registry.get(7);
    OMP_REQUIRE(draft.has_value());
    OMP_REQUIRE(
        registry
            .perform(7,
                     {.documentSessionId = draft->documentSessionId,
                      .documentId = 10,
                      .actionId = 1,
                      .slotId = 1,
                      .payload = {}},
                     start)
            .validation == DocumentRegistry::Validation::NotPublished);
    OMP_REQUIRE(registry.addSlot(
        7, 10, {.id = 1, .enabled = true, .label = "Backpack", .value = "Water x2"}));
    OMP_REQUIRE(registry.addSlot(
        7, 10, {.id = 2, .enabled = false, .label = "Locked", .value = "Rifle"}));
    OMP_REQUIRE(!registry.addSlot(
        7, 10, {.id = 1, .enabled = true, .label = "Duplicate", .value = {}}));
    OMP_REQUIRE(!registry.addAction(
        7, 10, {.id = 1, .slotId = 99, .flags = 0, .enabled = true, .label = "Invalid"}));
    OMP_REQUIRE(registry.addAction(
        7, 10, {.id = 1, .slotId = 1, .flags = 0, .enabled = true, .label = "Take"}));
    OMP_REQUIRE(registry.addAction(
        7, 10,
        {.id = 2,
         .slotId = 2,
         .flags = static_cast<std::uint16_t>(protocol::UiActionFlag::CloseOnSuccess),
         .enabled = true,
         .label = "Take locked"}));
    OMP_REQUIRE(registry.addAction(
        7, 10,
        {.id = 3,
         .slotId = 0,
         .flags = static_cast<std::uint16_t>(protocol::UiActionFlag::AllowPayload),
         .enabled = false,
         .label = "Rename"}));

    const auto published = registry.publish(7, 10, start);
    OMP_REQUIRE(published.has_value());
    OMP_REQUIRE(published->documentSessionId == 501);
    OMP_REQUIRE(published->slots.size() == 2);
    OMP_REQUIRE(published->actions.size() == 3);
    OMP_REQUIRE(!registry.addSlot(
        7, 10, {.id = 3, .enabled = true, .label = "Late", .value = {}}));

    const auto request = [](std::uint64_t session, std::uint32_t document,
                            std::uint32_t action, std::uint32_t slot,
                            std::string payload = {})
    {
        return protocol::UiDocumentActionRequest{.documentSessionId = session,
                                                  .documentId = document,
                                                  .actionId = action,
                                                  .slotId = slot,
                                                  .payload = std::move(payload)};
    };

    OMP_REQUIRE(registry.perform(9, request(501, 10, 1, 1), start).validation ==
                DocumentRegistry::Validation::UnknownPeer);
    OMP_REQUIRE(registry.perform(7, request(999, 10, 1, 1), start).validation ==
                DocumentRegistry::Validation::SessionMismatch);
    OMP_REQUIRE(registry.perform(7, request(501, 11, 1, 1), start).validation ==
                DocumentRegistry::Validation::DocumentMismatch);
    OMP_REQUIRE(registry.perform(7, request(501, 10, 99, 1), start).validation ==
                DocumentRegistry::Validation::UnknownAction);
    OMP_REQUIRE(registry.perform(7, request(501, 10, 3, 0), start).validation ==
                DocumentRegistry::Validation::DisabledAction);
    OMP_REQUIRE(registry.perform(7, request(501, 10, 1, 2), start).validation ==
                DocumentRegistry::Validation::SlotMismatch);
    OMP_REQUIRE(registry.perform(7, request(501, 10, 2, 2), start).validation ==
                DocumentRegistry::Validation::DisabledSlot);
    OMP_REQUIRE(registry.perform(7, request(501, 10, 1, 1, "forged"), start).validation ==
                DocumentRegistry::Validation::PayloadNotAllowed);
    OMP_REQUIRE(registry.perform(7, request(501, 10, 1, 1), start).validation ==
                DocumentRegistry::Validation::Accepted);
    OMP_REQUIRE(registry.get(7).has_value());
    OMP_REQUIRE(registry.perform(7, request(501, 10, 1, 1), start + 1000ms).validation ==
                DocumentRegistry::Validation::Expired);
    OMP_REQUIRE(!registry.get(7).has_value());

    OMP_REQUIRE(registry.begin(7, 20, "Confirm", 0, start));
    OMP_REQUIRE(registry.addAction(
        7, 20,
        {.id = 5,
         .slotId = 0,
         .flags = static_cast<std::uint16_t>(protocol::UiActionFlag::CloseOnSuccess),
         .enabled = true,
         .label = "Close"}));
    const auto second = registry.publish(7, 20, start);
    OMP_REQUIRE(second.has_value());
    const DocumentRegistry::ActionResult closed =
        registry.perform(7, request(second->documentSessionId, 20, 5, 0), start);
    OMP_REQUIRE(closed.validation == DocumentRegistry::Validation::Accepted);
    OMP_REQUIRE(closed.documentClosed);
    OMP_REQUIRE(!registry.get(7).has_value());
    OMP_REQUIRE(registry.perform(7, request(second->documentSessionId, 20, 5, 0), start)
                    .validation == DocumentRegistry::Validation::UnknownPeer);
}
