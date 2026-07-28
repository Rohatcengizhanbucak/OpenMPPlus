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

TransportModule::TransportModule(InputManager& input) : target_(input), document_(input) {}

std::string_view TransportModule::name() const
{
    return "client_transport";
}

bool TransportModule::start()
{
    if (active_.exchange(true))
        return true;

    ready_.store(false);
    targetMenuOpen_.store(false);
    {
        std::lock_guard lock(targetSnapshotMutex_);
        targetSnapshot_ = {};
    }
    {
        std::lock_guard lock(documentSnapshotMutex_);
        documentSnapshot_ = {};
    }
    {
        std::lock_guard lock(vehicleSnapshotMutex_);
        vehicleSnapshot_ = {};
    }
    clearTargetSelections();
    clearDocumentActions();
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
    targetMenuOpen_.store(false);
    active_.store(false);
    clearTargetSelections();
    clearDocumentActions();
    if (worker_.joinable())
        worker_.request_stop();
}

bool TransportModule::isReady() const
{
    return ready_.load();
}

bool TransportModule::isTargetMenuOpen() const
{
    return targetMenuOpen_.load();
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

DocumentController::Snapshot TransportModule::documentSnapshot() const
{
    std::lock_guard lock(documentSnapshotMutex_);
    return documentSnapshot_;
}

VehicleController::Snapshot TransportModule::vehicleSnapshot() const
{
    std::lock_guard lock(vehicleSnapshotMutex_);
    return vehicleSnapshot_;
}

bool TransportModule::queueDocumentAction(protocol::UiDocumentActionRequest request)
{
    if (!active_.load() || !ready_.load() || request.documentSessionId == 0 ||
        request.documentId == 0 || request.actionId == 0)
    {
        return false;
    }

    std::lock_guard lock(documentActionMutex_);
    if (!active_.load() || !ready_.load() ||
        documentActions_.size() >= kMaxQueuedDocumentActions)
    {
        return false;
    }

    documentActions_.push_back(std::move(request));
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
    document_.setActionSender(
        [this](const protocol::UiDocumentActionRequest& request,
               DocumentController::Clock::time_point now)
        {
            return controller_.sendApplication(protocol::MessageType::UiDocumentAction,
                                               protocol::encodeUiDocumentAction(request), now);
        });
    document_.setCloseSender(
        [this](std::uint64_t documentSessionId, DocumentController::Clock::time_point now)
        {
            return controller_.sendApplication(
                protocol::MessageType::UiDocumentClose,
                protocol::encodeUiDocumentClose(documentSessionId), now);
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
                document_.clear();
                vehicle_.clear();
                clearTargetSelections();
                clearDocumentActions();
                publishTargetSnapshot();
                publishDocumentSnapshot();
                publishVehicleSnapshot();
            }
            previousState = currentState;
        }
        if (currentState == ConnectionController::State::Ready)
        {
            const TargetController::Clock::time_point now = TargetController::Clock::now();
            drainTargetSelections(now);
            drainDocumentActions(now);
            document_.tick(readDocumentInput(), now);
            if (!document_.snapshot(now).active)
                target_.tick(readTargetInput(), now);
            publishTargetSnapshot(now);
            publishDocumentSnapshot(now);
            publishVehicleSnapshot(now);
        }
        std::this_thread::sleep_for(50ms);
    }

    target_.clear();
    document_.clear();
    vehicle_.clear();
    clearTargetSelections();
    clearDocumentActions();
    publishTargetSnapshot();
    publishDocumentSnapshot();
    publishVehicleSnapshot();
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
        return;
    }

    if (frame.header.messageType == protocol::MessageType::UiDocumentOpen)
    {
        protocol::UiDocumentOpen document;
        if (!protocol::decodeUiDocumentOpen(frame.payload, document))
        {
            ClientLog::instance().write("Rejected malformed UI document.");
            return;
        }

        target_.clear();
        clearTargetSelections();
        publishTargetSnapshot(now);
        if (!document_.applyOpen(std::move(document), now))
        {
            ClientLog::instance().write("Rejected invalid UI document.");
            return;
        }
        publishDocumentSnapshot(now);
        ClientLog::instance().write("Server-authoritative UI document opened.");
        return;
    }

    if (frame.header.messageType == protocol::MessageType::UiDocumentClose)
    {
        std::uint64_t documentSessionId{};
        if (!protocol::decodeUiDocumentClose(frame.payload, documentSessionId))
        {
            ClientLog::instance().write("Rejected malformed UI document close.");
            return;
        }
        document_.applyClose(documentSessionId);
        clearDocumentActions();
        publishDocumentSnapshot(now);
        ClientLog::instance().write("Server-authoritative UI document closed.");
        return;
    }

    if (frame.header.messageType == protocol::MessageType::VehicleState)
    {
        protocol::VehicleState state;
        if (!protocol::decodeVehicleState(frame.payload, state) ||
            !vehicle_.apply(state, now))
        {
            ClientLog::instance().write("Rejected malformed vehicle state.");
            return;
        }
        publishVehicleSnapshot(now);
        std::ostringstream message;
        message << "Server-authoritative vehicle state received: vehicle="
                << state.vehicleId << " speed=" << state.speedKph << '.';
        ClientLog::instance().write(message.str());
        return;
    }

    if (frame.header.messageType == protocol::MessageType::VehicleClear)
    {
        std::uint32_t vehicleId{};
        if (!protocol::decodeVehicleClear(frame.payload, vehicleId))
        {
            ClientLog::instance().write("Rejected malformed vehicle clear.");
            return;
        }
        vehicle_.applyClear(vehicleId);
        publishVehicleSnapshot(now);
        ClientLog::instance().write("Server-authoritative vehicle state cleared.");
    }
}

void TransportModule::publishTargetSnapshot(TargetController::Clock::time_point now)
{
    TargetController::Snapshot snapshot = target_.snapshot(now);
    targetMenuOpen_.store(snapshot.menuOpen);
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

void TransportModule::publishDocumentSnapshot(DocumentController::Clock::time_point now)
{
    DocumentController::Snapshot snapshot = document_.snapshot(now);
    std::lock_guard lock(documentSnapshotMutex_);
    if (documentSnapshot_ != snapshot)
        documentSnapshot_ = std::move(snapshot);
}

void TransportModule::drainDocumentActions(DocumentController::Clock::time_point now)
{
    std::deque<protocol::UiDocumentActionRequest> pending;
    {
        std::lock_guard lock(documentActionMutex_);
        pending.swap(documentActions_);
    }

    for (const protocol::UiDocumentActionRequest& request : pending)
    {
        const DocumentController::Snapshot current = document_.snapshot(now);
        if (!isUiDocumentActionAllowed(current, request))
        {
            std::ostringstream message;
            message << "Rejected stale UI document event: session="
                    << request.documentSessionId << " document=" << request.documentId
                    << " action=" << request.actionId << " slot=" << request.slotId << '.';
            ClientLog::instance().write(message.str());
            continue;
        }

        const bool sent = document_.perform(request, now);
        std::ostringstream message;
        message << (sent ? "Accepted" : "Rejected")
                << " UI document event: session=" << request.documentSessionId
                << " document=" << request.documentId << " action=" << request.actionId
                << " slot=" << request.slotId << '.';
        ClientLog::instance().write(message.str());
    }
}

void TransportModule::clearDocumentActions()
{
    std::lock_guard lock(documentActionMutex_);
    documentActions_.clear();
}

void TransportModule::publishVehicleSnapshot(VehicleController::Clock::time_point now)
{
    VehicleController::Snapshot snapshot = vehicle_.snapshot(now);
    std::lock_guard lock(vehicleSnapshotMutex_);
    if (vehicleSnapshot_ != snapshot)
        vehicleSnapshot_ = std::move(snapshot);
}

TargetController::InputState TransportModule::readTargetInput() const
{
    return {.focused = Win32RakTransport::isGameFocused(),
            .textInput = transport_.isTextInputActive(),
            .alt = keyDown(VK_MENU),
            .escape = keyDown(VK_ESCAPE),
            .rightMouse = keyDown(VK_RBUTTON)};
}

DocumentController::InputState TransportModule::readDocumentInput() const
{
    return {.focused = Win32RakTransport::isGameFocused(),
            .textInput = transport_.isTextInputActive(),
            .escape = keyDown(VK_ESCAPE),
            .rightMouse = keyDown(VK_RBUTTON)};
}
} // namespace omp_plus::client
