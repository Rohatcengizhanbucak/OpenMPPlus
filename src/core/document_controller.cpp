#include "openmp_plus/document_controller.hpp"

#include <algorithm>
#include <utility>

namespace omp_plus
{
DocumentController::DocumentController(InputManager& input) : input_(input) {}

void DocumentController::setActionSender(ActionSender sender)
{
    actionSender_ = std::move(sender);
}

void DocumentController::setCloseSender(CloseSender sender)
{
    closeSender_ = std::move(sender);
}

bool DocumentController::applyOpen(protocol::UiDocumentOpen document, Clock::time_point now)
{
    if (document.documentSessionId == 0 || document.documentId == 0 ||
        document.actions.empty())
    {
        return false;
    }

    clear();
    document_ = std::move(document);
    for (protocol::UiDocumentAction& action : document_->actions)
    {
        if (action.slotId == 0)
            continue;
        const auto slot = std::find_if(
            document_->slots.begin(), document_->slots.end(),
            [&action](const protocol::UiDocumentSlot& candidate)
            { return candidate.id == action.slotId; });
        if (slot == document_->slots.end())
        {
            clear();
            return false;
        }
        if (!slot->enabled)
            action.enabled = false;
    }
    expiresAt_ = now + std::chrono::milliseconds(document_->lifetimeMilliseconds);
    acquireLease(now);
    return true;
}

void DocumentController::applyClose(std::uint64_t documentSessionId)
{
    if (!document_ ||
        (documentSessionId != 0 && document_->documentSessionId != documentSessionId))
    {
        return;
    }
    clear();
}

void DocumentController::tick(const InputState& inputState, Clock::time_point now)
{
    if (!active(now))
    {
        clear();
        return;
    }

    if (inputState.escape || inputState.rightMouse)
    {
        if (closeSender_)
            static_cast<void>(closeSender_(document_->documentSessionId, now));
        clear();
        return;
    }

    if (!inputState.focused || inputState.textInput)
    {
        releaseLease();
        return;
    }

    if (!lease_)
        acquireLease(now);
    else
        static_cast<void>(input_.heartbeat(*lease_, kLeaseLifetime, now));
}

bool DocumentController::perform(const protocol::UiDocumentActionRequest& request,
                                 Clock::time_point now)
{
    const Snapshot current = snapshot(now);
    if (!actionSender_ || !isUiDocumentActionAllowed(current, request))
        return false;

    const auto action = std::find_if(
        document_->actions.begin(), document_->actions.end(),
        [&request](const protocol::UiDocumentAction& candidate)
        { return candidate.id == request.actionId; });
    if (!actionSender_(request, now))
        return false;

    if (action != document_->actions.end() &&
        protocol::hasFlag(action->flags, protocol::UiActionFlag::CloseOnSuccess))
    {
        clear();
    }
    return true;
}

void DocumentController::clear()
{
    releaseLease();
    document_.reset();
}

DocumentController::Snapshot DocumentController::snapshot(Clock::time_point now)
{
    if (!active(now))
    {
        clear();
        return {};
    }

    return {.active = true,
            .interactive = lease_.has_value(),
            .documentSessionId = document_->documentSessionId,
            .documentId = document_->documentId,
            .title = document_->title,
            .slots = document_->slots,
            .actions = document_->actions};
}

bool DocumentController::active(Clock::time_point now) const
{
    return document_ && now < expiresAt_;
}

void DocumentController::acquireLease(Clock::time_point now)
{
    if (!document_ || lease_)
        return;
    lease_ = input_.acquire(
        {.owner = "ui_document",
         .mode = InputMode::Modal,
         .resources = InputResource::Keyboard | InputResource::Mouse | InputResource::GameControls,
         .priority = 110,
         .lifetime = kLeaseLifetime},
        now);
}

void DocumentController::releaseLease()
{
    if (lease_)
    {
        static_cast<void>(input_.release(*lease_));
        lease_.reset();
    }
    static_cast<void>(input_.releaseOwner("ui_document"));
}

bool isUiDocumentActionAllowed(const DocumentController::Snapshot& snapshot,
                               const protocol::UiDocumentActionRequest& request)
{
    if (!snapshot.active || !snapshot.interactive || request.documentSessionId == 0 ||
        request.documentId == 0 || request.actionId == 0 ||
        snapshot.documentSessionId != request.documentSessionId ||
        snapshot.documentId != request.documentId ||
        request.payload.size() > protocol::kMaximumUiActionPayloadBytes)
    {
        return false;
    }

    const auto action = std::find_if(
        snapshot.actions.begin(), snapshot.actions.end(),
        [&request](const protocol::UiDocumentAction& candidate)
        { return candidate.id == request.actionId; });
    if (action == snapshot.actions.end() || !action->enabled || action->slotId != request.slotId ||
        (!request.payload.empty() &&
         !protocol::hasFlag(action->flags, protocol::UiActionFlag::AllowPayload)))
    {
        return false;
    }

    if (request.slotId == 0)
        return true;
    return std::any_of(
        snapshot.slots.begin(), snapshot.slots.end(),
        [&request](const protocol::UiDocumentSlot& slot)
        { return slot.id == request.slotId && slot.enabled; });
}
} // namespace omp_plus
