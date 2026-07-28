#include "transport_module.hpp"

#include "client_log.hpp"

#include <chrono>
#include <sstream>

namespace omp_plus::client
{
namespace
{
bool keyDown(int key)
{
    return (GetAsyncKeyState(key) & 0x8000) != 0;
}
} // namespace

TransportModule::TransportModule(InputManager& input) : target_(input) {}

std::string_view TransportModule::name() const
{
    return "client_transport";
}

bool TransportModule::start()
{
    if (active_.exchange(true))
        return true;

    ready_.store(false);
    {
        std::lock_guard lock(targetSnapshotMutex_);
        targetSnapshot_ = {};
    }
    clearTargetSelections();
    try
    {
        worker_ = std::jthread([this](std::stop_token stopToken) { run(stopToken); });
        return true;
    }
    catch (...)
    {
        ready_.store(false);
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
    ready_.store(false);
    active_.store(false);
    clearTargetSelections();
    if (worker_.joinable())
        worker_.request_stop();
}

bool TransportModule::isReady() const
{
    return ready_.load();
}

TargetController::Snapshot TransportModule::targetSnapshot() const
{
    std::lock_guard lock(targetSnapshotMutex_);
    return targetSnapshot_;
}

bool TransportModule::queueTargetSelection(TargetUiSelection selection)
{
    if (!active_.load() || !ready_.load() || selection.contextId == 0 ||
        selection.targetId == 0 || selection.optionId == 0)
    {
        return false;
    }

    std::lock_guard lock(targetSelectionMutex_);
    if (!active_.load() || !ready_.load() ||
        targetSelections_.size() >= kMaxQueuedTargetSelections)
        return false;

    targetSelections_.push_back(selection);
    return true;
}

void TransportModule::run(std::stop_token stopToken)
{
    using namespace std::chrono_literals;

    controller_.setApplicationHandler(
        [this](const protocol::Frame& frame, ConnectionController::Clock::time_point now)
        { handleApplicationFrame(frame, now); });
    target_.setModeSender(
        [this](const protocol::TargetMode& mode, TargetController::Clock::time_point now)
        {
            const std::vector<std::uint8_t> payload = protocol::encodeTargetMode(mode);
            return controller_.sendApplication(protocol::MessageType::TargetMode, payload, now);
        });
    target_.setSelectionSender(
        [this](const protocol::TargetSelection& selection, TargetController::Clock::time_point now)
        {
            const std::vector<std::uint8_t> payload = protocol::encodeTargetSelection(selection);
            return controller_.sendApplication(protocol::MessageType::TargetSelect, payload, now);
        });

    controller_.start();
    ConnectionController::State previousState = controller_.state();
    ClientLog::instance().write("Client transport worker started.");

    while (!stopToken.stop_requested() && active_.load())
    {
        controller_.tick();
        const ConnectionController::State currentState = controller_.state();
        ready_.store(currentState == ConnectionController::State::Ready);
        if (currentState != previousState)
        {
            std::ostringstream message;
            message << "Connection state: " << toString(previousState) << " -> "
                    << toString(currentState) << '.';
            ClientLog::instance().write(message.str());
            if (currentState != ConnectionController::State::Ready)
            {
                target_.clear();
                clearTargetSelections();
                publishTargetSnapshot();
            }
            previousState = currentState;
        }
        if (currentState == ConnectionController::State::Ready)
        {
            const TargetController::Clock::time_point now = TargetController::Clock::now();
            drainTargetSelections(now);
            target_.tick(readTargetInput(), now);
            publishTargetSnapshot(now);
        }
        std::this_thread::sleep_for(50ms);
    }

    target_.clear();
    clearTargetSelections();
    publishTargetSnapshot();
    ready_.store(false);
    controller_.stop();
    const ConnectionController::Diagnostics& diagnostics = controller_.diagnostics();
    std::ostringstream message;
    message << "Client transport stopped: handshakes=" << diagnostics.handshakes
            << " reconnects=" << diagnostics.reconnects << " sent=" << diagnostics.framesSent
            << " received=" << diagnostics.framesReceived
            << " rejected=" << diagnostics.framesRejected << '.';
    ClientLog::instance().write(message.str());
    ready_.store(false);
    active_.store(false);
}

void TransportModule::handleApplicationFrame(const protocol::Frame& frame,
                                             ConnectionController::Clock::time_point now)
{
    if (frame.header.messageType == protocol::MessageType::TargetContext)
    {
        protocol::TargetContext context;
        if (!protocol::decodeTargetContext(frame.payload, context) ||
            !target_.applyContext(context, now))
        {
            ClientLog::instance().write("Rejected malformed target context.");
            return;
        }

        std::ostringstream message;
        message << "Target context received: target=" << context.targetId
                << " options=" << context.options.size() << '.';
        ClientLog::instance().write(message.str());
        publishTargetSnapshot(now);
        return;
    }

    if (frame.header.messageType == protocol::MessageType::TargetClear)
    {
        std::uint64_t contextId{};
        if (!protocol::decodeTargetClear(frame.payload, contextId))
        {
            ClientLog::instance().write("Rejected malformed target clear.");
            return;
        }
        target_.applyClear(contextId, now);
        publishTargetSnapshot(now);
        ClientLog::instance().write("Target context cleared.");
    }
}

void TransportModule::publishTargetSnapshot(TargetController::Clock::time_point now)
{
    TargetController::Snapshot snapshot = target_.snapshot(now);
    std::lock_guard lock(targetSnapshotMutex_);
    if (targetSnapshot_ != snapshot)
        targetSnapshot_ = std::move(snapshot);
}

void TransportModule::drainTargetSelections(TargetController::Clock::time_point now)
{
    std::deque<TargetUiSelection> pending;
    {
        std::lock_guard lock(targetSelectionMutex_);
        pending.swap(targetSelections_);
    }

    for (const TargetUiSelection& selection : pending)
    {
        const TargetController::Snapshot current = target_.snapshot(now);
        if (!isTargetUiSelectionAllowed(current, selection))
        {
            std::ostringstream message;
            message << "Rejected stale target UI event: context=" << selection.contextId
                    << " target=" << selection.targetId
                    << " option=" << selection.optionId << '.';
            ClientLog::instance().write(message.str());
            continue;
        }

        const bool sent = target_.select(selection.optionId, now);
        std::ostringstream message;
        message << (sent ? "Accepted" : "Rejected") << " target UI event: context="
                << selection.contextId << " target=" << selection.targetId
                << " option=" << selection.optionId << '.';
        ClientLog::instance().write(message.str());
    }
}

void TransportModule::clearTargetSelections()
{
    std::lock_guard lock(targetSelectionMutex_);
    targetSelections_.clear();
}

TargetController::InputState TransportModule::readTargetInput() const
{
    const bool movement = keyDown('W') || keyDown('A') || keyDown('S') || keyDown('D') ||
                          keyDown(VK_UP) || keyDown(VK_DOWN) || keyDown(VK_LEFT) ||
                          keyDown(VK_RIGHT) || keyDown(VK_SPACE) || keyDown(VK_SHIFT) ||
                          keyDown(VK_CONTROL);
    return {.focused = Win32RakTransport::isGameFocused(),
            .textInput = transport_.isTextInputActive(),
            .alt = keyDown(VK_MENU),
            .escape = keyDown(VK_ESCAPE),
            .rightMouse = keyDown(VK_RBUTTON),
            .movement = movement};
}
} // namespace omp_plus::client
