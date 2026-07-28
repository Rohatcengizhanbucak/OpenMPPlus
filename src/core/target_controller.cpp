#include "openmp_plus/target_controller.hpp"

#include <algorithm>
#include <utility>

namespace omp_plus
{
TargetController::TargetController(InputManager& input) : input_(input) {}

void TargetController::setModeSender(ModeSender sender)
{
    modeSender_ = std::move(sender);
}

void TargetController::setSelectionSender(SelectionSender sender)
{
    selectionSender_ = std::move(sender);
}

bool TargetController::applyContext(protocol::TargetContext context, Clock::time_point now)
{
    if (context.contextId == 0 || context.targetId == 0 || context.options.empty())
        return false;

    closeMenu(false, now);
    context_ = std::move(context);
    expiresAt_ = now + std::chrono::milliseconds(context_->lifetimeMilliseconds);
    return true;
}

void TargetController::applyClear(std::uint64_t contextId, Clock::time_point now)
{
    if (!context_ || (contextId != 0 && context_->contextId != contextId))
        return;
    // TARGET_SELECT is itself the terminal server event. Sending TARGET_MODE(false)
    // afterwards races the server-owned registry entry that selection consumes.
    closeMenu(true, now, false);
}

void TargetController::tick(const InputState& inputState, Clock::time_point now)
{
    if (!active(now))
    {
        if (context_)
            closeMenu(true, now);
        lastAlt_ = inputState.alt;
        return;
    }

    if (menuOpen_)
    {
        if (!inputState.focused || inputState.textInput)
        {
            closeMenu(false, now);
        }
        else if (inputState.escape || inputState.rightMouse)
        {
            closeMenu(true, now);
        }
        else if (lease_)
        {
            static_cast<void>(input_.heartbeat(*lease_, kLeaseLifetime, now));
        }
    }

    if (inputState.focused && !inputState.textInput && inputState.alt && !lastAlt_ && context_)
    {
        if (protocol::hasFlag(context_->flags, protocol::TargetFlag::DirectSelect))
        {
            if (const protocol::TargetOption* option = firstEnabledOption())
                static_cast<void>(select(option->id, now));
        }
        else if (!menuOpen_)
        {
            openMenu(now);
        }
    }

    lastAlt_ = inputState.alt;
}

bool TargetController::select(std::uint32_t optionId, Clock::time_point now)
{
    if (!active(now) || !selectionSender_ || !findEnabledOption(optionId))
        return false;

    const protocol::TargetSelection selection{
        .contextId = context_->contextId, .targetId = context_->targetId, .optionId = optionId};
    if (!selectionSender_(selection, now))
        return false;

    // TARGET_SELECT consumes the server registry entry, so a trailing
    // TARGET_MODE(false) would always be stale.
    closeMenu(true, now, false);
    return true;
}

void TargetController::clear()
{
    closeMenu(true, Clock::now());
    lastAlt_ = false;
}

TargetController::Snapshot TargetController::snapshot(Clock::time_point now)
{
    if (!active(now))
    {
        if (context_)
            closeMenu(true, now);
        return {};
    }

    return {.active = true,
            .menuOpen = menuOpen_,
            .promptVisible = !protocol::hasFlag(context_->flags, protocol::TargetFlag::HidePrompt),
            .contextId = context_->contextId,
            .targetId = context_->targetId,
            .title = context_->title,
            .options = context_->options};
}

void TargetController::openMenu(Clock::time_point now)
{
    if (!context_ || menuOpen_)
        return;

    lease_ = input_.acquire(
        {.owner = "target_menu",
         .mode = InputMode::Modal,
         .resources = InputResource::Keyboard | InputResource::Mouse | InputResource::GameControls,
         .priority = 100,
         .lifetime = kLeaseLifetime},
        now);
    if (!lease_)
        return;

    const protocol::TargetMode mode{
        .contextId = context_->contextId, .targetId = context_->targetId, .opened = true};
    if (modeSender_ && !modeSender_(mode, now))
    {
        releaseLease();
        return;
    }
    menuOpen_ = true;
}

void TargetController::closeMenu(bool clearContext, Clock::time_point now, bool notifyServer)
{
    if (notifyServer && menuOpen_ && context_ && modeSender_)
    {
        const protocol::TargetMode mode{
            .contextId = context_->contextId, .targetId = context_->targetId, .opened = false};
        static_cast<void>(modeSender_(mode, now));
    }

    menuOpen_ = false;
    releaseLease();
    if (clearContext)
        context_.reset();
}

const protocol::TargetOption* TargetController::firstEnabledOption() const
{
    if (!context_)
        return nullptr;
    const auto option =
        std::find_if(context_->options.begin(), context_->options.end(),
                     [](const protocol::TargetOption& candidate) { return candidate.enabled; });
    return option == context_->options.end() ? nullptr : &*option;
}

const protocol::TargetOption* TargetController::findEnabledOption(std::uint32_t optionId) const
{
    if (!context_)
        return nullptr;
    const auto option = std::find_if(context_->options.begin(), context_->options.end(),
                                     [optionId](const protocol::TargetOption& candidate)
                                     { return candidate.id == optionId && candidate.enabled; });
    return option == context_->options.end() ? nullptr : &*option;
}

bool TargetController::active(Clock::time_point now) const
{
    return context_ && now < expiresAt_;
}

void TargetController::releaseLease()
{
    if (lease_)
    {
        static_cast<void>(input_.release(*lease_));
        lease_.reset();
    }
    static_cast<void>(input_.releaseOwner("target_menu"));
}
} // namespace omp_plus
