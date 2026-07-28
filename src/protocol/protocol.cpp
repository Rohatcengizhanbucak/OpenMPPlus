#include "openmp_plus/protocol.hpp"

#include <algorithm>
#include <array>
#include <limits>
#include <stdexcept>
#include <string_view>
#include <unordered_set>

namespace omp_plus::protocol
{
namespace
{
constexpr std::array<std::uint8_t, 4> kMagic{'O', 'M', 'P', '+'};
constexpr std::size_t kMaximumBuildIdBytes = 40;

class Writer
{
  public:
    void u8(std::uint8_t value)
    {
        bytes_.push_back(value);
    }

    void u16(std::uint16_t value)
    {
        bytes_.push_back(static_cast<std::uint8_t>(value & 0xFFU));
        bytes_.push_back(static_cast<std::uint8_t>((value >> 8U) & 0xFFU));
    }

    void u32(std::uint32_t value)
    {
        for (unsigned shift = 0; shift < 32; shift += 8)
            bytes_.push_back(static_cast<std::uint8_t>((value >> shift) & 0xFFU));
    }

    void u64(std::uint64_t value)
    {
        for (unsigned shift = 0; shift < 64; shift += 8)
            bytes_.push_back(static_cast<std::uint8_t>((value >> shift) & 0xFFU));
    }

    void raw(std::span<const std::uint8_t> bytes)
    {
        bytes_.insert(bytes_.end(), bytes.begin(), bytes.end());
    }

    [[nodiscard]] std::vector<std::uint8_t> take()
    {
        return std::move(bytes_);
    }

  private:
    std::vector<std::uint8_t> bytes_;
};

class Reader
{
  public:
    explicit Reader(std::span<const std::uint8_t> bytes) : bytes_(bytes) {}

    [[nodiscard]] bool u8(std::uint8_t& value)
    {
        if (remaining() < 1)
            return false;
        value = bytes_[offset_++];
        return true;
    }

    [[nodiscard]] bool u16(std::uint16_t& value)
    {
        if (remaining() < 2)
            return false;
        value = static_cast<std::uint16_t>(bytes_[offset_]) |
                static_cast<std::uint16_t>(bytes_[offset_ + 1]) << 8U;
        offset_ += 2;
        return true;
    }

    [[nodiscard]] bool u32(std::uint32_t& value)
    {
        if (remaining() < 4)
            return false;
        value = 0;
        for (unsigned shift = 0; shift < 32; shift += 8)
            value |= static_cast<std::uint32_t>(bytes_[offset_++]) << shift;
        return true;
    }

    [[nodiscard]] bool u64(std::uint64_t& value)
    {
        if (remaining() < 8)
            return false;
        value = 0;
        for (unsigned shift = 0; shift < 64; shift += 8)
            value |= static_cast<std::uint64_t>(bytes_[offset_++]) << shift;
        return true;
    }

    [[nodiscard]] bool raw(std::size_t size, std::span<const std::uint8_t>& value)
    {
        if (remaining() < size)
            return false;
        value = bytes_.subspan(offset_, size);
        offset_ += size;
        return true;
    }

    [[nodiscard]] std::size_t remaining() const
    {
        return bytes_.size() - offset_;
    }

  private:
    std::span<const std::uint8_t> bytes_;
    std::size_t offset_{};
};

[[nodiscard]] bool isKnownMessage(std::uint16_t raw)
{
    switch (static_cast<MessageType>(raw))
    {
    case MessageType::Hello:
    case MessageType::Welcome:
    case MessageType::Ping:
    case MessageType::Pong:
    case MessageType::Error:
    case MessageType::TargetContext:
    case MessageType::TargetClear:
    case MessageType::TargetMode:
    case MessageType::TargetSelect:
    case MessageType::UiDocumentOpen:
    case MessageType::UiDocumentClose:
    case MessageType::UiDocumentAction:
    case MessageType::VehicleState:
    case MessageType::VehicleClear:
        return true;
    }
    return false;
}

void writeVersion(Writer& writer, Version version)
{
    writer.u16(version.major);
    writer.u16(version.minor);
    writer.u16(version.patch);
}

[[nodiscard]] bool readVersion(Reader& reader, Version& version)
{
    return reader.u16(version.major) && reader.u16(version.minor) && reader.u16(version.patch);
}

[[nodiscard]] bool containsNull(std::string_view value)
{
    return value.find('\0') != std::string_view::npos;
}

[[nodiscard]] bool containsNull(std::span<const std::uint8_t> value)
{
    return std::find(value.begin(), value.end(), std::uint8_t{0}) != value.end();
}
} // namespace

std::vector<std::uint8_t> encodeFrame(const FrameHeader& header,
                                      std::span<const std::uint8_t> payload)
{
    if (payload.size() > kMaximumPayloadBytes)
        throw std::length_error("OpenMP+ payload exceeds the protocol limit.");

    Writer writer;
    writer.raw(kMagic);
    writer.u16(header.protocolVersion);
    writer.u16(kHeaderBytes);
    writer.u16(static_cast<std::uint16_t>(header.messageType));
    writer.u16(header.flags);
    writer.u64(header.sessionId);
    writer.u32(header.sequence);
    writer.u32(header.requestId);
    writer.u32(static_cast<std::uint32_t>(payload.size()));
    writer.raw(payload);
    return writer.take();
}

DecodeResult decodeFrame(std::span<const std::uint8_t> bytes)
{
    DecodeResult result;
    if (bytes.size() < kHeaderBytes)
    {
        result.error = DecodeError::TooShort;
        return result;
    }

    Reader reader(bytes);
    std::span<const std::uint8_t> magic;
    std::uint16_t headerBytes{};
    std::uint16_t message{};
    std::uint32_t payloadBytes{};

    if (!reader.raw(kMagic.size(), magic) ||
        !std::equal(magic.begin(), magic.end(), kMagic.begin()))
    {
        result.error = DecodeError::BadMagic;
        return result;
    }

    if (!reader.u16(result.frame.header.protocolVersion) || !reader.u16(headerBytes) ||
        !reader.u16(message) || !reader.u16(result.frame.header.flags) ||
        !reader.u64(result.frame.header.sessionId) || !reader.u32(result.frame.header.sequence) ||
        !reader.u32(result.frame.header.requestId) || !reader.u32(payloadBytes))
    {
        result.error = DecodeError::TooShort;
        return result;
    }

    if (result.frame.header.protocolVersion != kProtocolVersion)
    {
        result.error = DecodeError::UnsupportedVersion;
        return result;
    }
    if (headerBytes != kHeaderBytes)
    {
        result.error = DecodeError::BadHeaderSize;
        return result;
    }
    if (!isKnownMessage(message))
    {
        result.error = DecodeError::UnknownMessage;
        return result;
    }
    if (payloadBytes > kMaximumPayloadBytes)
    {
        result.error = DecodeError::PayloadTooLarge;
        return result;
    }
    if (reader.remaining() != payloadBytes)
    {
        result.error = DecodeError::SizeMismatch;
        return result;
    }

    result.frame.header.messageType = static_cast<MessageType>(message);
    result.frame.payload.assign(bytes.begin() + kHeaderBytes, bytes.end());
    return result;
}

std::vector<std::uint8_t> encodeClientHello(const ClientHello& hello)
{
    if (hello.buildId.size() > kMaximumBuildIdBytes)
        throw std::length_error("OpenMP+ build id exceeds the protocol limit.");

    Writer writer;
    writeVersion(writer, hello.clientVersion);
    writer.u64(hello.capabilities);
    writer.u8(static_cast<std::uint8_t>(hello.buildId.size()));
    writer.raw(std::span<const std::uint8_t>(
        reinterpret_cast<const std::uint8_t*>(hello.buildId.data()), hello.buildId.size()));
    return writer.take();
}

bool decodeClientHello(std::span<const std::uint8_t> bytes, ClientHello& hello)
{
    Reader reader(bytes);
    std::uint8_t buildIdBytes{};
    if (!readVersion(reader, hello.clientVersion) || !reader.u64(hello.capabilities) ||
        !reader.u8(buildIdBytes) || buildIdBytes > kMaximumBuildIdBytes ||
        reader.remaining() != buildIdBytes)
    {
        return false;
    }

    std::span<const std::uint8_t> buildId;
    if (!reader.raw(buildIdBytes, buildId))
        return false;

    hello.buildId.assign(reinterpret_cast<const char*>(buildId.data()), buildId.size());
    return true;
}

std::vector<std::uint8_t> encodeServerWelcome(const ServerWelcome& welcome)
{
    Writer writer;
    writeVersion(writer, welcome.serverVersion);
    writer.u64(welcome.acceptedCapabilities);
    writer.u32(welcome.heartbeatMilliseconds);
    return writer.take();
}

bool decodeServerWelcome(std::span<const std::uint8_t> bytes, ServerWelcome& welcome)
{
    Reader reader(bytes);
    return readVersion(reader, welcome.serverVersion) && reader.u64(welcome.acceptedCapabilities) &&
           reader.u32(welcome.heartbeatMilliseconds) && reader.remaining() == 0;
}

std::vector<std::uint8_t> encodeTargetContext(const TargetContext& context)
{
    if (context.contextId == 0 || context.targetId == 0 ||
        context.title.size() > kMaximumTargetTitleBytes || context.options.empty() ||
        context.options.size() > kMaximumTargetOptions)
    {
        throw std::invalid_argument("OpenMP+ target context is invalid.");
    }

    Writer writer;
    writer.u64(context.contextId);
    writer.u32(context.targetId);
    writer.u16(context.lifetimeMilliseconds);
    writer.u16(context.flags);
    writer.u8(static_cast<std::uint8_t>(context.title.size()));
    writer.raw(std::span<const std::uint8_t>(
        reinterpret_cast<const std::uint8_t*>(context.title.data()), context.title.size()));
    writer.u8(static_cast<std::uint8_t>(context.options.size()));

    std::unordered_set<std::uint32_t> optionIds;
    for (const TargetOption& option : context.options)
    {
        if (option.id == 0 || option.label.size() > kMaximumTargetLabelBytes ||
            !optionIds.insert(option.id).second)
        {
            throw std::invalid_argument("OpenMP+ target option is invalid.");
        }

        writer.u32(option.id);
        writer.u8(option.enabled ? 1 : 0);
        writer.u8(static_cast<std::uint8_t>(option.label.size()));
        writer.raw(std::span<const std::uint8_t>(
            reinterpret_cast<const std::uint8_t*>(option.label.data()), option.label.size()));
    }
    return writer.take();
}

bool decodeTargetContext(std::span<const std::uint8_t> bytes, TargetContext& context)
{
    Reader reader(bytes);
    std::uint8_t titleBytes{};
    std::uint8_t optionCount{};
    if (!reader.u64(context.contextId) || !reader.u32(context.targetId) ||
        !reader.u16(context.lifetimeMilliseconds) || !reader.u16(context.flags) ||
        !reader.u8(titleBytes) || titleBytes > kMaximumTargetTitleBytes)
    {
        return false;
    }

    std::span<const std::uint8_t> title;
    if (!reader.raw(titleBytes, title) || !reader.u8(optionCount) || optionCount == 0 ||
        optionCount > kMaximumTargetOptions)
    {
        return false;
    }
    context.title.assign(reinterpret_cast<const char*>(title.data()), title.size());
    context.options.clear();
    context.options.reserve(optionCount);

    std::unordered_set<std::uint32_t> optionIds;
    for (std::uint8_t index = 0; index < optionCount; ++index)
    {
        TargetOption option;
        std::uint8_t enabled{};
        std::uint8_t labelBytes{};
        if (!reader.u32(option.id) || !reader.u8(enabled) || enabled > 1 ||
            !reader.u8(labelBytes) || labelBytes > kMaximumTargetLabelBytes)
        {
            return false;
        }

        std::span<const std::uint8_t> label;
        if (!reader.raw(labelBytes, label) || option.id == 0 || !optionIds.insert(option.id).second)
        {
            return false;
        }
        option.enabled = enabled != 0;
        option.label.assign(reinterpret_cast<const char*>(label.data()), label.size());
        context.options.push_back(std::move(option));
    }

    if (context.contextId == 0 || context.targetId == 0 || reader.remaining() != 0)
        return false;

    if (context.lifetimeMilliseconds == 0)
        context.lifetimeMilliseconds = kDefaultTargetLifetimeMilliseconds;
    context.lifetimeMilliseconds =
        std::min(context.lifetimeMilliseconds, kMaximumTargetLifetimeMilliseconds);
    return true;
}

std::vector<std::uint8_t> encodeTargetClear(std::uint64_t contextId)
{
    Writer writer;
    writer.u64(contextId);
    return writer.take();
}

bool decodeTargetClear(std::span<const std::uint8_t> bytes, std::uint64_t& contextId)
{
    Reader reader(bytes);
    return reader.u64(contextId) && reader.remaining() == 0;
}

std::vector<std::uint8_t> encodeTargetMode(const TargetMode& mode)
{
    Writer writer;
    writer.u64(mode.contextId);
    writer.u32(mode.targetId);
    writer.u8(mode.opened ? 1 : 0);
    return writer.take();
}

bool decodeTargetMode(std::span<const std::uint8_t> bytes, TargetMode& mode)
{
    Reader reader(bytes);
    std::uint8_t opened{};
    if (!reader.u64(mode.contextId) || !reader.u32(mode.targetId) || !reader.u8(opened) ||
        opened > 1 || reader.remaining() != 0)
    {
        return false;
    }
    mode.opened = opened != 0;
    return mode.contextId != 0 && mode.targetId != 0;
}

std::vector<std::uint8_t> encodeTargetSelection(const TargetSelection& selection)
{
    Writer writer;
    writer.u64(selection.contextId);
    writer.u32(selection.targetId);
    writer.u32(selection.optionId);
    return writer.take();
}

bool decodeTargetSelection(std::span<const std::uint8_t> bytes, TargetSelection& selection)
{
    Reader reader(bytes);
    return reader.u64(selection.contextId) && reader.u32(selection.targetId) &&
           reader.u32(selection.optionId) && reader.remaining() == 0 && selection.contextId != 0 &&
           selection.targetId != 0 && selection.optionId != 0;
}

std::vector<std::uint8_t> encodeUiDocumentOpen(const UiDocumentOpen& document)
{
    if (document.documentSessionId == 0 || document.documentId == 0 ||
        document.title.size() > kMaximumUiDocumentTitleBytes ||
        containsNull(document.title) ||
        document.slots.size() > kMaximumUiDocumentSlots || document.actions.empty() ||
        document.actions.size() > kMaximumUiDocumentActions)
    {
        throw std::invalid_argument("OpenMP+ UI document is invalid.");
    }

    Writer writer;
    writer.u64(document.documentSessionId);
    writer.u32(document.documentId);
    writer.u32(document.lifetimeMilliseconds);
    writer.u8(static_cast<std::uint8_t>(document.title.size()));
    writer.raw(std::span<const std::uint8_t>(
        reinterpret_cast<const std::uint8_t*>(document.title.data()), document.title.size()));
    writer.u8(static_cast<std::uint8_t>(document.slots.size()));

    std::unordered_set<std::uint32_t> slotIds;
    for (const UiDocumentSlot& slot : document.slots)
    {
        if (slot.id == 0 || slot.label.size() > kMaximumUiSlotLabelBytes ||
            slot.value.size() > kMaximumUiSlotValueBytes || containsNull(slot.label) ||
            containsNull(slot.value) || !slotIds.insert(slot.id).second)
        {
            throw std::invalid_argument("OpenMP+ UI document slot is invalid.");
        }

        writer.u32(slot.id);
        writer.u8(slot.enabled ? 1 : 0);
        writer.u8(static_cast<std::uint8_t>(slot.label.size()));
        writer.raw(std::span<const std::uint8_t>(
            reinterpret_cast<const std::uint8_t*>(slot.label.data()), slot.label.size()));
        writer.u8(static_cast<std::uint8_t>(slot.value.size()));
        writer.raw(std::span<const std::uint8_t>(
            reinterpret_cast<const std::uint8_t*>(slot.value.data()), slot.value.size()));
    }

    writer.u8(static_cast<std::uint8_t>(document.actions.size()));
    std::unordered_set<std::uint32_t> actionIds;
    constexpr std::uint16_t allowedFlags =
        static_cast<std::uint16_t>(UiActionFlag::CloseOnSuccess) |
        static_cast<std::uint16_t>(UiActionFlag::AllowPayload);
    for (const UiDocumentAction& action : document.actions)
    {
        if (action.id == 0 || action.label.size() > kMaximumUiActionLabelBytes ||
            containsNull(action.label) || (action.flags & ~allowedFlags) != 0 ||
            !actionIds.insert(action.id).second ||
            (action.slotId != 0 && !slotIds.contains(action.slotId)))
        {
            throw std::invalid_argument("OpenMP+ UI document action is invalid.");
        }

        writer.u32(action.id);
        writer.u32(action.slotId);
        writer.u16(action.flags);
        writer.u8(action.enabled ? 1 : 0);
        writer.u8(static_cast<std::uint8_t>(action.label.size()));
        writer.raw(std::span<const std::uint8_t>(
            reinterpret_cast<const std::uint8_t*>(action.label.data()), action.label.size()));
    }
    return writer.take();
}

bool decodeUiDocumentOpen(std::span<const std::uint8_t> bytes, UiDocumentOpen& document)
{
    Reader reader(bytes);
    std::uint8_t titleBytes{};
    std::uint8_t slotCount{};
    if (!reader.u64(document.documentSessionId) || !reader.u32(document.documentId) ||
        !reader.u32(document.lifetimeMilliseconds) || !reader.u8(titleBytes) ||
        titleBytes > kMaximumUiDocumentTitleBytes)
    {
        return false;
    }

    std::span<const std::uint8_t> title;
    if (!reader.raw(titleBytes, title) || containsNull(title) || !reader.u8(slotCount) ||
        slotCount > kMaximumUiDocumentSlots)
    {
        return false;
    }
    document.title.assign(reinterpret_cast<const char*>(title.data()), title.size());
    document.slots.clear();
    document.slots.reserve(slotCount);

    std::unordered_set<std::uint32_t> slotIds;
    for (std::uint8_t index = 0; index < slotCount; ++index)
    {
        UiDocumentSlot slot;
        std::uint8_t enabled{};
        std::uint8_t labelBytes{};
        std::uint8_t valueBytes{};
        if (!reader.u32(slot.id) || !reader.u8(enabled) || enabled > 1 ||
            !reader.u8(labelBytes) || labelBytes > kMaximumUiSlotLabelBytes)
        {
            return false;
        }

        std::span<const std::uint8_t> label;
        std::span<const std::uint8_t> value;
        if (!reader.raw(labelBytes, label) || containsNull(label) ||
            !reader.u8(valueBytes) ||
            valueBytes > kMaximumUiSlotValueBytes || !reader.raw(valueBytes, value) ||
            containsNull(value) || slot.id == 0 || !slotIds.insert(slot.id).second)
        {
            return false;
        }
        slot.enabled = enabled != 0;
        slot.label.assign(reinterpret_cast<const char*>(label.data()), label.size());
        slot.value.assign(reinterpret_cast<const char*>(value.data()), value.size());
        document.slots.push_back(std::move(slot));
    }

    std::uint8_t actionCount{};
    if (!reader.u8(actionCount) || actionCount == 0 ||
        actionCount > kMaximumUiDocumentActions)
    {
        return false;
    }
    document.actions.clear();
    document.actions.reserve(actionCount);

    std::unordered_set<std::uint32_t> actionIds;
    constexpr std::uint16_t allowedFlags =
        static_cast<std::uint16_t>(UiActionFlag::CloseOnSuccess) |
        static_cast<std::uint16_t>(UiActionFlag::AllowPayload);
    for (std::uint8_t index = 0; index < actionCount; ++index)
    {
        UiDocumentAction action;
        std::uint8_t enabled{};
        std::uint8_t labelBytes{};
        if (!reader.u32(action.id) || !reader.u32(action.slotId) ||
            !reader.u16(action.flags) || (action.flags & ~allowedFlags) != 0 ||
            !reader.u8(enabled) || enabled > 1 || !reader.u8(labelBytes) ||
            labelBytes > kMaximumUiActionLabelBytes)
        {
            return false;
        }

        std::span<const std::uint8_t> label;
        if (!reader.raw(labelBytes, label) || containsNull(label) || action.id == 0 ||
            !actionIds.insert(action.id).second ||
            (action.slotId != 0 && !slotIds.contains(action.slotId)))
        {
            return false;
        }
        action.enabled = enabled != 0;
        action.label.assign(reinterpret_cast<const char*>(label.data()), label.size());
        document.actions.push_back(std::move(action));
    }

    if (document.documentSessionId == 0 || document.documentId == 0 ||
        reader.remaining() != 0)
    {
        return false;
    }
    if (document.lifetimeMilliseconds == 0)
        document.lifetimeMilliseconds = kDefaultUiDocumentLifetimeMilliseconds;
    document.lifetimeMilliseconds =
        std::min(document.lifetimeMilliseconds, kMaximumUiDocumentLifetimeMilliseconds);
    return true;
}

std::vector<std::uint8_t> encodeUiDocumentClose(std::uint64_t documentSessionId)
{
    Writer writer;
    writer.u64(documentSessionId);
    return writer.take();
}

bool decodeUiDocumentClose(std::span<const std::uint8_t> bytes,
                           std::uint64_t& documentSessionId)
{
    Reader reader(bytes);
    return reader.u64(documentSessionId) && reader.remaining() == 0;
}

std::vector<std::uint8_t>
encodeUiDocumentAction(const UiDocumentActionRequest& request)
{
    if (request.documentSessionId == 0 || request.documentId == 0 ||
        request.actionId == 0 || request.payload.size() > kMaximumUiActionPayloadBytes ||
        containsNull(request.payload))
    {
        throw std::invalid_argument("OpenMP+ UI document action request is invalid.");
    }

    Writer writer;
    writer.u64(request.documentSessionId);
    writer.u32(request.documentId);
    writer.u32(request.actionId);
    writer.u32(request.slotId);
    writer.u8(static_cast<std::uint8_t>(request.payload.size()));
    writer.raw(std::span<const std::uint8_t>(
        reinterpret_cast<const std::uint8_t*>(request.payload.data()), request.payload.size()));
    return writer.take();
}

bool decodeUiDocumentAction(std::span<const std::uint8_t> bytes,
                            UiDocumentActionRequest& request)
{
    Reader reader(bytes);
    std::uint8_t payloadBytes{};
    if (!reader.u64(request.documentSessionId) || !reader.u32(request.documentId) ||
        !reader.u32(request.actionId) || !reader.u32(request.slotId) ||
        !reader.u8(payloadBytes) || payloadBytes > kMaximumUiActionPayloadBytes ||
        reader.remaining() != payloadBytes)
    {
        return false;
    }

    std::span<const std::uint8_t> payload;
    if (!reader.raw(payloadBytes, payload))
        return false;
    if (containsNull(payload))
        return false;
    request.payload.assign(reinterpret_cast<const char*>(payload.data()), payload.size());
    return request.documentSessionId != 0 && request.documentId != 0 &&
           request.actionId != 0;
}

std::vector<std::uint8_t> encodeVehicleState(const VehicleState& state)
{
    constexpr std::uint16_t allowedFlags =
        static_cast<std::uint16_t>(VehicleFlag::Engine) |
        static_cast<std::uint16_t>(VehicleFlag::Locked) |
        static_cast<std::uint16_t>(VehicleFlag::Lights);
    if (state.vehicleId == 0 || state.speedKph > kMaximumVehicleSpeedKph ||
        state.healthPercent > 100 || state.fuelPercent > 100 ||
        (state.flags & ~allowedFlags) != 0)
    {
        throw std::invalid_argument("OpenMP+ vehicle state is invalid.");
    }

    Writer writer;
    writer.u32(state.vehicleId);
    writer.u16(state.lifetimeMilliseconds);
    writer.u16(state.speedKph);
    writer.u8(state.healthPercent);
    writer.u8(state.fuelPercent);
    writer.u16(state.flags);
    return writer.take();
}

bool decodeVehicleState(std::span<const std::uint8_t> bytes, VehicleState& state)
{
    Reader reader(bytes);
    constexpr std::uint16_t allowedFlags =
        static_cast<std::uint16_t>(VehicleFlag::Engine) |
        static_cast<std::uint16_t>(VehicleFlag::Locked) |
        static_cast<std::uint16_t>(VehicleFlag::Lights);
    if (!reader.u32(state.vehicleId) || !reader.u16(state.lifetimeMilliseconds) ||
        !reader.u16(state.speedKph) || !reader.u8(state.healthPercent) ||
        !reader.u8(state.fuelPercent) || !reader.u16(state.flags) ||
        reader.remaining() != 0 || state.vehicleId == 0 ||
        state.speedKph > kMaximumVehicleSpeedKph || state.healthPercent > 100 ||
        state.fuelPercent > 100 || (state.flags & ~allowedFlags) != 0)
    {
        return false;
    }

    if (state.lifetimeMilliseconds == 0)
        state.lifetimeMilliseconds = kDefaultVehicleStateLifetimeMilliseconds;
    state.lifetimeMilliseconds =
        std::min(state.lifetimeMilliseconds, kMaximumVehicleStateLifetimeMilliseconds);
    return true;
}

std::vector<std::uint8_t> encodeVehicleClear(std::uint32_t vehicleId)
{
    Writer writer;
    writer.u32(vehicleId);
    return writer.take();
}

bool decodeVehicleClear(std::span<const std::uint8_t> bytes, std::uint32_t& vehicleId)
{
    Reader reader(bytes);
    return reader.u32(vehicleId) && reader.remaining() == 0;
}

const char* toString(DecodeError error)
{
    switch (error)
    {
    case DecodeError::None:
        return "none";
    case DecodeError::TooShort:
        return "too_short";
    case DecodeError::BadMagic:
        return "bad_magic";
    case DecodeError::UnsupportedVersion:
        return "unsupported_version";
    case DecodeError::BadHeaderSize:
        return "bad_header_size";
    case DecodeError::UnknownMessage:
        return "unknown_message";
    case DecodeError::PayloadTooLarge:
        return "payload_too_large";
    case DecodeError::SizeMismatch:
        return "size_mismatch";
    case DecodeError::MalformedPayload:
        return "malformed_payload";
    }
    return "unknown";
}
} // namespace omp_plus::protocol
